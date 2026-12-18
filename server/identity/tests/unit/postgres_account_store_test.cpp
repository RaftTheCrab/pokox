// P2: Postgres-backed account/friend store.
//
// Always-on parts: the embedded migration SQL must match the canonical
// server/identity/migrations/*.sql files, and the text[] codec must round-trip.
// Live parts run only when POKO_PG_CONNECTION is set; without a server they
// print SKIP and exit 0 so CI (no Postgres) stays green. Live records use
// timestamp-suffixed explicit ids: SignInService mints the fixed id space
// (u-000000000001...) that real sign-ins use, and this test must never
// overwrite a real account on a shared database.
#include "poko/identity/postgres_account_store.hpp"

#include <chrono>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace poko::identity;

namespace {

// Comment-free, whitespace-collapsed SQL for the file-vs-embedded comparison.
// A comment consumes its terminating newline so comment boundaries contribute
// nothing; runs of whitespace collapse; edges are trimmed.
std::string normalize_sql(const std::string& raw) {
  std::string out;
  std::size_t i = 0;
  while (i < raw.size()) {
    if (raw.compare(i, 2, "--") == 0) {
      while (i < raw.size() && raw[i] != '\n') ++i;
      if (i < raw.size()) ++i; // consume the newline that ends the comment
      continue;
    }
    if (std::isspace(static_cast<unsigned char>(raw[i]))) {
      out += ' ';
      while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
      continue;
    }
    out += raw[i++];
  }
  const auto first = out.find_first_not_of(' ');
  const auto last = out.find_last_not_of(' ');
  return first == std::string::npos ? "" : out.substr(first, last - first + 1);
}

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

int live_errors(const std::string& conn) {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  // Timestamp-suffixed ids so repeated runs never fight over immutable keys.
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::string uid_a = "u-test-" + std::to_string(now) + "-a";
  const std::string uid_b = "u-test-" + std::to_string(now) + "-b";
  const std::string fb_a = "fb-test-" + std::to_string(now) + "-a";
  const std::string fb_b = "fb-test-" + std::to_string(now) + "-b";

  AccountRecord alice;
  alice.user_id = uid_a;
  alice.firebase_uid = fb_a;
  alice.email = "a@pokox.test";
  alice.display_name = "Alice Test";
  alice.roles = {{"player"}};

  // Construction runs migrations; constructing twice proves idempotency.
  PostgresAccountStore store(conn);
  store.run_migrations();
  store.insert(alice);

  // A second store instance (fresh connection) resolves the same account —
  // the process-boundary persistence shape.
  PostgresAccountStore store2(conn);
  const auto found = store2.find_by_firebase_uid(fb_a);
  check(found.has_value() && found->user_id == uid_a, "account persists across stores");
  const auto by_id = store2.find_by_user_id(uid_a);
  check(by_id.has_value() && by_id->display_name == "Alice Test", "find_by_user_id resolves");
  check(by_id.has_value() && by_id->roles.size() == 1 && by_id->roles[0].name == "player",
        "roles round-trip through text[]");
  check(!store2.find_by_firebase_uid("fb-never-inserted-" + std::to_string(now)).has_value(),
        "unknown firebase uid resolves to nullopt");

  // Update: platform-owned trust and roles survive (IDN-01 discipline).
  auto promoted = alice;
  promoted.trust_level = TrustLevel::kModerator;
  promoted.roles.push_back({"moderator"});
  store2.update(promoted);
  const auto after = store2.find_by_user_id(uid_a);
  check(after.has_value() && after->trust_level == TrustLevel::kModerator, "trust survives update");
  check(after.has_value() && after->roles.size() == 2, "roles survive update");

  // Friends: add an edge, list it back through the other store; re-adding
  // updates the state in place rather than duplicating.
  AccountRecord bob;
  bob.user_id = uid_b;
  bob.firebase_uid = fb_b;
  bob.roles = {{"player"}};
  store2.insert(bob);
  store2.add_friend(uid_a, uid_b, "accepted");
  store2.add_friend(uid_a, uid_b, "accepted"); // idempotent upsert
  const auto friends = store2.list_friends(uid_a);
  check(friends.size() == 1, "one friend edge after duplicate add");
  check(!friends.empty() && friends[0].friend_id == uid_b, "edge points at Bob");
  check(!friends.empty() && friends[0].state == "accepted", "edge state stored");
  check(store2.list_friends(uid_b).empty(), "edges are directional");

  // Special characters survive the literal escaping.
  const std::string tricky_name = "O'Brien \"the\" \\score\\";
  auto tweaked = *store2.find_by_user_id(uid_a);
  tweaked.display_name = tricky_name;
  store2.update(tweaked);
  check(store2.find_by_user_id(uid_a)->display_name == tricky_name,
        "quotes and backslashes round-trip");

  return errors;
}

} // namespace

int main() {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  // text[] codec round-trip, including specials and empties.
  const std::vector<std::string> roles = {"player", "a\"b", "c\\d", "two words"};
  check(parse_text_array(encode_text_array(roles)) == roles, "array codec round-trip");
  check(encode_text_array({}) == "{}", "empty array encodes to {}");
  check(parse_text_array("{}").empty(), "empty array parses to empty vector");

  // Postgres's canonical OUTPUT grammar: elements are unquoted when they need
  // no quoting (SELECT roles on a real row yields {player}) and quoted with
  // backslash escapes when they do. The parser must accept both forms --
  // row_to_record used to throw on the bare form and every existing account
  // failed sign-in with the host's generic ERR sign-in.
  const auto eq = [&](const std::vector<std::string>& got,
                      const std::vector<std::string>& want, const char* what) {
    check(got == want, what);
  };
  eq(parse_text_array("{player}"), {"player"}, "bare single element parses");
  eq(parse_text_array("{\"player\"}"), {"player"}, "quoted single element parses");
  eq(parse_text_array("{a,b}"), {"a", "b"}, "bare multi-element parses");
  eq(parse_text_array("{\"a,b\",\"c\\\"d\"}"), {"a,b", "c\"d"}, "quoted specials parse");
  eq(parse_text_array("{\"\",\"x\"}"), {"", "x"}, "empty-string element parses");
  eq(parse_text_array("{\"two words\"}"), {"two words"}, "space stays quoted form");
  eq(parse_text_array(" {} "), {}, "whitespace around empty literal tolerated");
  eq(parse_text_array(" {player,other} "), {"player", "other"}, "whitespace around bare elements");
  eq(parse_text_array("{a , b}"), {"a ", " b"}, "interior whitespace is element content");
  eq(parse_text_array(encode_text_array({"player"})), {"player"}, "encode->parse single");
  eq(parse_text_array(encode_text_array({"a,b", "c\"d", "", "e\\f"})),
     {"a,b", "c\"d", "", "e\\f"}, "encode->parse specials round-trip");

  // Genuinely malformed literals must still throw.
  for (const char* bad : {"player", "{", "}", "{a,,b}", "{a,}", "{\"unterminated}", "{"}) {
    bool threw = false;
    try { parse_text_array(bad); } catch (const std::exception&) { threw = true; }
    check(threw, "malformed literal rejected");
  }

  // Embedded migrations must match the canonical .sql files. The compile
  // definition carries the repo source dir (CMakeLists).
  const std::string dir = POKO_IDENTITY_MIGRATIONS_DIR;
  check(normalize_sql(kAccountsMigrationSql) ==
            normalize_sql(read_file(dir + "/0001_accounts.sql")),
        "0001_accounts.sql matches the embedded SQL");
  check(normalize_sql(kFriendsMigrationSql) ==
            normalize_sql(read_file(dir + "/0002_friends.sql")),
        "0002_friends.sql matches the embedded SQL");

  if (const char* conn = std::getenv("POKO_PG_CONNECTION"); conn && *conn) {
    try {
      // Surface the failure instead of aborting silently (MSVC Debug abort
      // exits 3 with no output when a live-section exception escapes main).
      errors += live_errors(conn);
    } catch (const std::exception& e) {
      std::cerr << "LIVE-ERROR: " << e.what() << "\n";
      ++errors;
    }
  } else {
    std::cout << "SKIP: POKO_PG_CONNECTION not set; live Postgres store tests skipped\n";
  }

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "identity postgres_account_store tests passed\n";
  return 0;
}
