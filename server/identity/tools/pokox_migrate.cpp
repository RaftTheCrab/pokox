// pokox-migrate: applies pending PokoX identity schema migrations.
//
//   pokox-migrate [connection-string]
//
// The connection string comes from argv[1] or $POKO_PG_CONNECTION — the same
// environment knob the host reads. Idempotent: re-running on an up-to-date
// schema is a no-op. Exit codes: 0 migrated (or already current), 2 refused
// (no connection string), 1 failed.
#include "poko/identity/account_store_selector.hpp"
#include "poko/identity/postgres_account_store.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
  std::string conn;
  if (argc > 1) conn = argv[1];
  if (conn.empty()) {
    if (const char* env = std::getenv(poko::identity::kPgConnectionEnv)) conn = env;
  }
  if (conn.empty()) {
    std::cerr << "usage: pokox-migrate [connection-string]   "
                 "(or set $" << poko::identity::kPgConnectionEnv << ")\n";
    return 2;
  }
  try {
    poko::identity::PostgresAccountStore store(conn);
    store.run_migrations();
    std::cout << "pokox-migrate: schema is up to date\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "pokox-migrate: " << e.what() << "\n";
    return 1;
  }
}
