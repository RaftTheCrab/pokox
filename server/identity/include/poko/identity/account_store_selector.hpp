// P2: host-wiring glue. Selects the account store from POKO_PG_CONNECTION:
// set -> PostgresAccountStore (durable; migrations run at construction, so an
// unreachable database fails host startup instead of silently losing
// sign-ins), unset -> in-memory (the pre-P2 behavior; local dev and CI).
// No CLI flag by design — the environment is the only selector.
#ifndef POKO_IDENTITY_ACCOUNT_STORE_SELECTOR_HPP
#define POKO_IDENTITY_ACCOUNT_STORE_SELECTOR_HPP

#include "poko/identity/postgres_account_store.hpp"

#include <cstdlib>
#include <memory>
#include <string>

namespace poko::identity {

inline constexpr const char* kPgConnectionEnv = "POKO_PG_CONNECTION";

class AccountStoreSelector {
 public:
  AccountStoreSelector() {
    if (const char* conn = std::getenv(kPgConnectionEnv); conn && *conn) {
      postgres_ = std::make_unique<PostgresAccountStore>(conn);
      active_ = "postgres";
    } else {
      active_ = "in-memory";
    }
  }

  // The selected store; the reference is stable for the selector's lifetime.
  [[nodiscard]] AccountStore& store() {
    return postgres_ ? static_cast<AccountStore&>(*postgres_) : memory_;
  }

  // Startup-log name: "postgres" or "in-memory".
  [[nodiscard]] const std::string& active_name() const noexcept { return active_; }

 private:
  InMemoryAccountStore memory_;
  std::unique_ptr<PostgresAccountStore> postgres_;
  std::string active_;
};

} // namespace poko::identity

#endif
