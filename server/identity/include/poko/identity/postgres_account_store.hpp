// P2: the durable AccountStore. Same interface and AccountRecord shape as the
// in-memory store (IDN-01); the rows live in Postgres, so accounts and friend
// lists survive a kill -9 (the replan P2 exit). One persistent wire connection
// guarded by a mutex, transparently reconnected after a transport failure —
// every statement this store issues is a single idempotent statement.
// Migrations run on construction; pokox-migrate runs them standalone.
#ifndef POKO_IDENTITY_POSTGRES_ACCOUNT_STORE_HPP
#define POKO_IDENTITY_POSTGRES_ACCOUNT_STORE_HPP

#include "poko/identity/account_record.hpp"
#include "poko/identity/friend_store.hpp"
#include "poko/identity/pg_connection.hpp"
#include "poko/identity/pg_wire_client.hpp"
#include "poko/identity/sign_in.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace poko::identity {

// -- 0001_accounts: user_id is the immutable PK; firebase_uid is a claim
// field with a uniqueness constraint so one account owns one Firebase identity.
inline constexpr const char* kAccountsMigrationSql = R"SQL(
CREATE TABLE IF NOT EXISTS pokox_accounts (
  user_id      text PRIMARY KEY,
  firebase_uid text NOT NULL UNIQUE,
  email        text NOT NULL DEFAULT '',
  display_name text NOT NULL DEFAULT '',
  trust_level  smallint NOT NULL DEFAULT 1,
  roles        text[] NOT NULL DEFAULT '{}',
  device_ids   text[] NOT NULL DEFAULT '{}',
  created_at   timestamptz NOT NULL DEFAULT now(),
  updated_at   timestamptz NOT NULL DEFAULT now()
);
)SQL";

// -- 0002_friends: the social half. Both endpoints must be real accounts, so
// the FKs point at pokox_accounts(user_id).
inline constexpr const char* kFriendsMigrationSql = R"SQL(
CREATE TABLE IF NOT EXISTS pokox_friends (
  user_id    text NOT NULL REFERENCES pokox_accounts(user_id),
  friend_id  text NOT NULL REFERENCES pokox_accounts(user_id),
  state      text NOT NULL DEFAULT 'pending',
  created_at timestamptz NOT NULL DEFAULT now(),
  PRIMARY KEY (user_id, friend_id)
);
CREATE INDEX IF NOT EXISTS pokox_friends_friend_idx ON pokox_friends (friend_id);
)SQL";

inline constexpr const char* kSchemaMigrationsTableSql = R"SQL(
CREATE TABLE IF NOT EXISTS pokox_schema_migrations (
  version    int PRIMARY KEY,
  name       text NOT NULL,
  applied_at timestamptz NOT NULL DEFAULT now()
);
)SQL";

// -- 0003_host_schema_move: the three host-owned tables follow the portal's
// tables into the portal schema; the host's unqualified SQL keeps resolving
// them through the connection's search_path, which the DSN's options
// parameter pins to portal (OD-7 P2). SET SCHEMA cannot carry IF NOT EXISTS,
// so each move is to_regclass-guarded inside a DO block — the same idiom as
// the portal's 0005. The ledger needs one extra branch: a session whose
// search_path already points at portal has the runner's CREATE TABLE IF NOT
// EXISTS create an empty portal ledger before this block runs; that case
// backfills the public ledger's history and drops the public shell (the one
// guarded destructive statement here, intentional). run_migrations() applies
// this version first — see the comment on its migration list. The two
// statements travel as separate run() calls (per-statement, inside the
// version's transaction) so no multi-statement string ever rides the wire.
inline constexpr const char* kHostSchemaMoveCreateSchemaSql =
    "CREATE SCHEMA IF NOT EXISTS portal;";

inline constexpr const char* kHostSchemaMoveDoSql = R"SQL(
DO $$
BEGIN
IF to_regclass('public.pokox_accounts') IS NOT NULL THEN
ALTER TABLE public.pokox_accounts SET SCHEMA portal;
END IF;
IF to_regclass('public.pokox_friends') IS NOT NULL THEN
ALTER TABLE public.pokox_friends SET SCHEMA portal;
END IF;
IF to_regclass('public.pokox_schema_migrations') IS NOT NULL THEN
IF to_regclass('portal.pokox_schema_migrations') IS NULL THEN
ALTER TABLE public.pokox_schema_migrations SET SCHEMA portal;
ELSE
INSERT INTO portal.pokox_schema_migrations (version, name, applied_at)
SELECT version, name, applied_at FROM public.pokox_schema_migrations s
WHERE NOT EXISTS (SELECT 1 FROM portal.pokox_schema_migrations p WHERE p.version = s.version);
DROP TABLE public.pokox_schema_migrations;
END IF;
END IF;
END $$;
)SQL";

// Escapes a literal for the simple-query protocol. The client never changes
// standard_conforming_strings, so a doubled quote is a complete escape.
inline std::string pg_quote_literal(const std::string& s) {
  std::string out = "'";
  out.reserve(s.size() + 2);
  for (const char c : s) {
    if (c == '\'') out += "''";
    else out.push_back(c);
  }
  out += "'";
  return out;
}

// text[] <-> Postgres array-literal text form. Every element is written
// quoted with backslash-escaped specials, which the parser mirrors.
inline std::string encode_text_array(const std::vector<std::string>& items) {
  if (items.empty()) return "{}";
  std::string out = "{";
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (i != 0) out += ",";
    out += '"';
    for (const char c : items[i]) {
      if (c == '"' || c == '\\') out += '\\';
      out.push_back(c);
    }
    out += '"';
  }
  out += "}";
  return out;
}

inline std::vector<std::string> parse_text_array(const std::string& literal) {
  std::vector<std::string> items;
  if (literal.size() < 2 || literal.front() != '{' || literal.back() != '}')
    throw std::runtime_error("postgres: malformed array literal: " + literal);
  std::size_t i = 1;
  while (i + 1 < literal.size()) {
    if (literal[i] == ',') { ++i; continue; }
    if (literal[i] != '"') throw std::runtime_error("postgres: unsupported array element: " + literal);
    std::string item;
    ++i;
    while (i < literal.size() && literal[i] != '"') {
      if (literal[i] == '\\' && i + 1 < literal.size()) ++i;
      item.push_back(literal[i]);
      ++i;
    }
    items.push_back(std::move(item));
    ++i; // closing quote
  }
  return items;
}

class PostgresAccountStore final : public AccountStore, public FriendStore {
 public:
  // `run_migrations` defaults to true: construction connects and applies
  // pending migrations, so a host pointed at an unreachable database fails
  // fast instead of serving sign-ins that cannot persist.
  explicit PostgresAccountStore(const std::string& connection_string,
                                bool run_migrations_on_start = true)
      : info_(parse_pg_connection_string(connection_string)) {
    if (run_migrations_on_start) this->run_migrations();
  }

  // -- AccountStore --------------------------------------------------------
  std::optional<AccountRecord> find_by_firebase_uid(const std::string& firebase_uid) override {
    std::lock_guard<std::mutex> lock(mutex_);
    return find_one("SELECT user_id, firebase_uid, email, display_name, trust_level, roles, "
                    "device_ids FROM pokox_accounts WHERE firebase_uid = " +
                    pg_quote_literal(firebase_uid));
  }

  std::optional<AccountRecord> find_by_user_id(const std::string& user_id) override {
    std::lock_guard<std::mutex> lock(mutex_);
    return find_one("SELECT user_id, firebase_uid, email, display_name, trust_level, roles, "
                    "device_ids FROM pokox_accounts WHERE user_id = " +
                    pg_quote_literal(user_id));
  }

  void insert(const AccountRecord& record) override { upsert(record); }
  void update(const AccountRecord& record) override { upsert(record); }

  // -- FriendStore ---------------------------------------------------------
  void add_friend(const std::string& user_id, const std::string& friend_id,
                  const std::string& state) override {
    std::lock_guard<std::mutex> lock(mutex_);
    connection().run(
        "INSERT INTO pokox_friends (user_id, friend_id, state) VALUES (" +
        pg_quote_literal(user_id) + ", " + pg_quote_literal(friend_id) + ", " +
        pg_quote_literal(state) + ") ON CONFLICT (user_id, friend_id) "
        "DO UPDATE SET state = EXCLUDED.state");
  }

  std::vector<FriendEdge> list_friends(const std::string& user_id) override {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto result = connection().run(
        "SELECT user_id, friend_id, state FROM pokox_friends WHERE user_id = " +
        pg_quote_literal(user_id) + " ORDER BY created_at, friend_id");
    std::vector<FriendEdge> edges;
    edges.reserve(result.rows.size());
    for (const auto& row : result.rows) {
      edges.push_back({column(row, 0), column(row, 1), column(row, 2)});
    }
    return edges;
  }

  // -- migrations ----------------------------------------------------------
  // Idempotent and race-safe: each pending migration applies inside a
  // transaction holding a Postgres advisory lock, recorded in
  // pokox_schema_migrations, so N hosts can start concurrently. Every
  // version is all-or-nothing: its statements, its ledger INSERT and the
  // COMMIT travel as individual run() calls inside one explicit transaction,
  // and any failure propagates (the wire client heals the transport but
  // never retries), leaving the version unrecorded for the next start.
  // NEVER send a multi-statement string here — per-statement calls keep each
  // failure attributable to one statement.
  void run_migrations() {
    std::lock_guard<std::mutex> lock(mutex_);
    connection().run(kSchemaMigrationsTableSql);
    // The host schema move is applied FIRST: once the DSN carries options=-c
    // search_path=portal, the CREATE TABLE IF NOT EXISTS above resolves into
    // portal and creates an empty portal ledger there; moving the host tables
    // before versions 1 and 2 re-check means they see the moved (real)
    // ledger's rows instead of re-running against an empty one and
    // shadowing the real tables with empty portal twins.
    //
    // The move records under 1000003, a host-reserved ledger version: the
    // shared ledger's small ints belong to the portal's migration history
    // (its version 3 is portal_player_state) — recording the move as version
    // 3 collided with the backfilled history (23505) on every pinned-DSN
    // start, which is what corrupted the OD-7 rebuild.
    const Migration migrations[] = {
        {kHostSchemaMoveVersion, "host_schema_move",
         {kHostSchemaMoveCreateSchemaSql, kHostSchemaMoveDoSql}},
        {1, "accounts", {kAccountsMigrationSql}},
        {2, "friends", {kFriendsMigrationSql}},
    };
    for (const auto& m : migrations) {
      const auto seen = connection().run(
          "SELECT 1 FROM pokox_schema_migrations WHERE version = " + std::to_string(m.version));
      if (!seen.rows.empty()) continue;
      connection().run("BEGIN");
      // pg_advisory_xact_lock serialises concurrent hosts; key is arbitrary
      // but fixed (bump the table lock to a new key if the layout ever forks).
      connection().run("SELECT pg_advisory_xact_lock(61694820321)");
      const auto again = connection().run(
          "SELECT 1 FROM pokox_schema_migrations WHERE version = " + std::to_string(m.version));
      if (!again.rows.empty()) {
        connection().run("COMMIT");
        continue;
      }
      for (const auto& statement : m.statements) connection().run(statement);
      connection().run("INSERT INTO pokox_schema_migrations (version, name) VALUES (" +
                       std::to_string(m.version) + ", " + pg_quote_literal(m.name) + ")");
      connection().run("COMMIT");
    }
  }

 private:
  static constexpr int kHostSchemaMoveVersion = 1000003;

  struct Migration {
    int version;
    const char* name;
    std::vector<std::string> statements;
  };

  PgWireClient& connection() {
    if (!conn_) conn_ = std::make_unique<PgWireClient>(info_);
    return *conn_;
  }

  std::optional<AccountRecord> find_one(const std::string& sql) {
    const auto result = connection().run(sql);
    if (result.rows.empty()) return std::nullopt;
    return row_to_record(result.rows[0]);
  }

  // Matches the in-memory store's semantics: both insert() and update()
  // overwrite the stored record wholesale.
  void upsert(const AccountRecord& record) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> roles;
    roles.reserve(record.roles.size());
    for (const auto& role : record.roles) roles.push_back(role.name);
    connection().run(
        "INSERT INTO pokox_accounts (user_id, firebase_uid, email, display_name, trust_level, "
        "roles, device_ids, updated_at) VALUES (" +
        pg_quote_literal(record.user_id) + ", " + pg_quote_literal(record.firebase_uid) + ", " +
        pg_quote_literal(record.email) + ", " + pg_quote_literal(record.display_name) + ", " +
        std::to_string(static_cast<int>(record.trust_level)) + ", " +
        pg_quote_literal(encode_text_array(roles)) + "::text[], " +
        pg_quote_literal(encode_text_array(record.device_ids)) + "::text[], now()) "
        "ON CONFLICT (user_id) DO UPDATE SET firebase_uid = EXCLUDED.firebase_uid, "
        "email = EXCLUDED.email, display_name = EXCLUDED.display_name, "
        "trust_level = EXCLUDED.trust_level, roles = EXCLUDED.roles, "
        "device_ids = EXCLUDED.device_ids, updated_at = now()");
  }

  static std::string column(const PgWireClient::Row& row, std::size_t i) {
    return row.columns[i].value_or("");
  }

  static AccountRecord row_to_record(const PgWireClient::Row& row) {
    AccountRecord record;
    record.user_id = column(row, 0);
    record.firebase_uid = column(row, 1);
    record.email = column(row, 2);
    record.display_name = column(row, 3);
    record.trust_level = static_cast<TrustLevel>(std::stoi(column(row, 4)));
    for (const auto& role : parse_text_array(column(row, 5))) record.roles.push_back({role});
    record.device_ids = parse_text_array(column(row, 6));
    return record;
  }

  PgConnectionInfo info_;
  std::unique_ptr<PgWireClient> conn_;
  std::mutex mutex_;
};

} // namespace poko::identity

#endif
