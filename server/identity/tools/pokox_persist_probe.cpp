// P2 persistence probe: the executable form of the kill -9 exit test.
//
//   pokox_persist_probe seed   <user_id>   (env or argv: Postgres connection)
//   pokox_persist_probe verify <user_id>
//
// `seed` inserts an account plus one friend edge, then exits — the process is
// gone before `verify` runs, so a successful verify shows the records survived
// full process death (the property the P2 exit criterion asks for: kill the
// host, accounts and friend lists survive). The connection string is read
// from POKO_PG_CONNECTION or argv[3] and is never printed.
#include "poko/identity/postgres_account_store.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

std::string connection_from(int argc, char** argv) {
  if (const char* env = std::getenv("POKO_PG_CONNECTION"); env != nullptr && *env != '\0') {
    return env;
  }
  const std::string arg = argc > 3 ? argv[3] : "";
  if (!arg.empty()) return arg;
  std::cerr << "no connection: set POKO_PG_CONNECTION or pass it as argv[3]\n";
  std::exit(2);
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::cerr << "usage: pokox_persist_probe <seed|verify> <user_id> [connection]\n";
    return 2;
  }
  const std::string mode = argv[1];
  const std::string user_id = argv[2];
  try {
    poko::identity::PostgresAccountStore store(connection_from(argc, argv));
    if (mode == "seed") {
      poko::identity::AccountRecord record;
      record.user_id = user_id;
      record.firebase_uid = "probe-" + user_id;
      record.email = "probe@example.invalid";
      record.display_name = "Persist Probe";
      record.trust_level = poko::identity::TrustLevel::kBasic;
      store.insert(record);
      poko::identity::AccountRecord friend_record;
      friend_record.user_id = user_id + "-friend";
      friend_record.firebase_uid = "probe-" + user_id + "-friend";
      friend_record.email = "probe-friend@example.invalid";
      friend_record.display_name = "Persist Probe Friend";
      friend_record.trust_level = poko::identity::TrustLevel::kBasic;
      store.insert(friend_record);
      store.add_friend(user_id, user_id + "-friend", "accepted");
      std::cout << "SEEDED " << user_id << "\n";
      return 0;
    }
    if (mode == "verify") {
      const auto found = store.find_by_user_id(user_id);
      if (!found.has_value()) {
        std::cout << "MISSING " << user_id << "\n";
        return 1;
      }
      const auto friends = store.list_friends(user_id);
      std::cout << "FOUND " << found->user_id << " display_name=" << found->display_name
                << " friends=" << friends.size() << "\n";
      return friends.empty() ? 1 : 0;
    }
    std::cerr << "unknown mode: " << mode << "\n";
    return 2;
  } catch (const std::exception& e) {
    std::cerr << "probe error: " << e.what() << "\n";
    return 1;
  }
}
