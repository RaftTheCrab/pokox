// G10: the production ledger must conserve value under one million posts.
#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void check(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << "G10 failed: " << message << '\n';
    std::exit(1);
  }
}

poko::economy::Transaction transaction(std::uint32_t index) {
  using namespace poko::economy;
  const std::int64_t amount = 1 + static_cast<std::int64_t>(index % 10'000);

  Transaction tx;
  tx.tx_id = "g10:" + std::to_string(index);
  tx.idem_key = tx.tx_id;
  tx.type = TxType::asset_buy;
  tx.currency = (index & 1U) == 0U ? "pokoins" : "shares";
  tx.created_at = index;
  tx.rows = {
      {account_name(player_account("load-player")), AccountType::player,
       -amount},
      {account_name(system_account("load-treasury")), AccountType::system,
       amount},
  };
  return tx;
}

}  // namespace

int main() {
  using namespace poko::economy;
  constexpr std::uint32_t kTransactionCount = 1'000'000;

  Ledger ledger;
  ledger.reserve(kTransactionCount);
  for (std::uint32_t index = 0; index < kTransactionCount; ++index) {
    check(ledger.post(transaction(index)) == LedgerError::none,
          "a balanced transaction was rejected");
  }

  check(ledger.size() == kTransactionCount,
        "the append-only ledger lost a transaction");
  check(ledger.total() == 0,
        "the sum of all rows changed after one million transactions");
  check(ledger.verify("g10:0") && ledger.verify("g10:999999"),
        "the transaction index lost an endpoint");

  const Transaction duplicate = transaction(kTransactionCount - 1);
  check(ledger.post(duplicate) == LedgerError::duplicate_tx,
        "a duplicate transaction id was accepted");
  check(ledger.size() == kTransactionCount && ledger.total() == 0,
        "duplicate rejection mutated the conserved ledger");

  std::cout << "G10 one-million-transaction conservation passed\n";
  return 0;
}
