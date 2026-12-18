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

// text[] <-> Postgres array-literal text form. encode_text_array writes every
// element quoted with backslash-escaped specials; parse_text_array accepts the
// full Postgres OUTPUT grammar too — the server emits elements UNQUOTED when
// they need no quoting (SELECT roles on a real row yields {player}), so a bare
// element reads until ',' or the closing brace. Whitespace around the literal
// is tolerated; genuinely malformed literals still throw.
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
  const auto is_space = [](char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
  };
  std::size_t i = 0;
  while (i < literal.size() && is_space(literal[i])) ++i;
  std::size_t end = literal.size();
  while (end > i && is_space(literal[end - 1])) --end;
  if (end - i < 2 || literal[i] != '{' || literal[end - 1] != '}')
    throw std::runtime_error("postgres: malformed array literal: " + literal);
  ++i;   // opening brace
  --end; // exclusive bound at the closing brace

  while (i < end) {
    std::string item;
    if (literal[i] == '"') { // quoted element: backslash escapes the next char
      ++i;
      while (i < end && literal[i] != '"') {
        if (literal[i] == '\\' && i + 1 < end) ++i;
        item.push_back(literal[i]);
        ++i;
      }
      if (i >= end)
        throw std::runtime_error("postgres: unterminated array element: " + literal);
      ++i; // closing quote
    } else { // bare element: Postgres omits quotes when none are needed
      while (i < end && literal[i] != ',') {
        if (literal[i] == '\\' && i + 1 < end) ++i;
        item.push_back(literal[i]);
        ++i;
      }
      // An empty element must be written quoted (""); a bare slot between
      // commas is malformed, same as the server rejects it.
      if (item.empty())
        throw std::runtime_error("postgres: empty unquoted element: " + literal);
    }
    items.push_back(std::move(item));
    if (i < end) {
      if (literal[i] != ',')
        throw std::runtime_error("postgres: expected ',' between elements: " + literal);
      ++i;
      if (i == end)
        throw std::runtime_error("postgres: trailing comma in array literal: " + literal);
    }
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
  // pokox_schema_migrations, so N hosts can start concurrently.
  void run_migrations() {
    std::lock_guard<std::mutex> lock(mutex_);
    connection().run(kSchemaMigrationsTableSql);
    const Migration migrations[] = {
        {1, "accounts", kAccountsMigrationSql},
        {2, "friends", kFriendsMigrationSql},
    };
    for (const auto& m : migrations) {
      const auto seen = connection().run(
          "SELECT 1 FROM pokox_schema_migrations WHERE version = " + std::to_string(m.version));
      if (!seen.rows.empty()) continue;
      connection().run("BEGIN;");
      // pg_advisory_xact_lock serialises concurrent hosts; key is arbitrary
      // but fixed (bump the table lock to a new key if the layout ever forks).
      connection().run("SELECT pg_advisory_xact_lock(61694820321)");
      const auto again = connection().run(
          "SELECT 1 FROM pokox_schema_migrations WHERE version = " + std::to_string(m.version));
      if (!again.rows.empty()) {
        connection().run("COMMIT;");
        continue;
      }
      connection().run(m.sql);
      connection().run("INSERT INTO pokox_schema_migrations (version, name) VALUES (" +
                       std::to_string(m.version) + ", " + pg_quote_literal(m.name) + ")");
      connection().run("COMMIT;");
    }
  }

 private:
  struct Migration {
    int version;
    const char* name;
    const char* sql;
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
