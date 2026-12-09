// G10 (phase 5 exit gate, docs/plan/01-roadmap-and-gates.md): "ledger
// conservation under load". ECO-01's invariant is that every transaction's
// rows sum to zero, so the whole ledger sums to zero: every mint debits
// system:mint, every sink credits void. A handful of unit rows prove the
// rule; this gate proves it survives a million transactions, which is where
// an accumulator overflow, an index that silently stops rejecting duplicates
// or a rounding path that loses a pokoin would actually show up.
//
// The gate is deterministic: no clocks feed the data, the only clock reads
// are the wall-time report at the end, and the pseudo-random amounts come
// from a fixed-seed SplitMix64 so a failure reproduces exactly.
//
// What it posts (four real production shapes, cycled):
//   weekly_grant  mint -> player
//   play_payout   mint -> developer
//   asset_buy     player -> developer + void (the 15% tax sink)
//   share_buy     player -> escrow (locked, not yet settled)
//
// What it asserts:
//   1. ledger.total() == 0 sampled every 10,000 posts, and at the end
//   2. system:mint is monotonically non-increasing (minting never reverses)
//   3. the minted total never exceeds kSupplyCap
//   4. a duplicate tx_id is still refused after a million inserts
//   5. a 100-account sample's derived balance equals a full row rescan
//   6. the sum of every account's balance is zero (conservation by account,
//      not only by transaction)
#include "poko/economy/ledger.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, std::string_view message) {
  if (!condition) {
    ++failures;
    std::cerr << "G10 FAIL: " << message << '\n';
  }
}

// SplitMix64: fixed seed, no clock, so every run posts the same million
// transactions and a failure is reproducible by transaction index.
class Rng {
 public:
  explicit Rng(std::uint64_t seed) : state_(seed) {}

  std::uint64_t next() {
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  }

  // Inclusive range, bounded so no amount can approach the supply cap.
  std::int64_t in_range(std::int64_t low, std::int64_t high) {
    const std::uint64_t span = static_cast<std::uint64_t>(high - low + 1);
    return low + static_cast<std::int64_t>(next() % span);
  }

 private:
  std::uint64_t state_;
};

constexpr std::size_t kTransactions = 1'000'000;
constexpr std::size_t kSampleEvery = 10'000;
constexpr std::size_t kPlayers = 5'000;
constexpr std::size_t kDevelopers = 250;

std::string player_id(std::size_t index) {
  return "p-" + std::to_string(index % kPlayers);
}

std::string developer_id(std::size_t index) {
  return "d-" + std::to_string(index % kDevelopers);
}

}  // namespace

int main() {
  using namespace poko::economy;

  Ledger ledger;
  ledger.reserve(kTransactions);

  Rng rng(0x504F4B4FC0FFEEULL);

  const std::string mint = account_name(system_account("mint"));
  const std::string treasury = account_name(system_account("treasury"));
  const std::string sink = account_name(void_account());

  std::int64_t minted = 0;
  std::int64_t previous_mint_balance = 0;
  bool mint_monotonic = true;
  bool supply_cap_held = true;
  bool conserved_every_sample = true;
  std::size_t accepted = 0;

  const auto started = std::chrono::steady_clock::now();

  for (std::size_t index = 0; index < kTransactions; ++index) {
    Transaction tx;
    tx.tx_id = "g10-" + std::to_string(index);
    tx.idem_key = tx.tx_id;
    tx.created_at = static_cast<std::uint64_t>(index);

    switch (index % 4) {
      case 0: {
        // weekly_grant: mint -> player.
        const std::int64_t amount = rng.in_range(500, 2'500);
        tx.type = TxType::weekly_grant;
        tx.rows = {
            {mint, AccountType::system, -amount},
            {account_name(player_account(player_id(index))), AccountType::player, amount},
        };
        minted += amount;
        break;
      }
      case 1: {
        // play_payout: mint -> developer, whole with the developer.
        const std::int64_t amount = rng.in_range(5, 400);
        tx.type = TxType::play_payout;
        tx.rows = {
            {mint, AccountType::system, -amount},
            {account_name(developer_account(developer_id(index))), AccountType::developer, amount},
        };
        minted += amount;
        break;
      }
      case 2: {
        // asset_buy: player -> developer plus the 15% tax into void.
        const std::int64_t amount = rng.in_range(40, 3'000);
        const std::int64_t tax = round_ratio(amount, 15, 100);
        tx.type = TxType::asset_buy;
        tx.rows = {
            {account_name(player_account(player_id(index))), AccountType::player, -amount},
            {account_name(developer_account(developer_id(index))), AccountType::developer, amount - tax},
            {sink, AccountType::void_account, tax},
        };
        break;
      }
      default: {
        // share_buy: player -> escrow, held until settlement.
        const std::int64_t amount = rng.in_range(100, 5'000);
        tx.type = TxType::share_buy;
        tx.rows = {
            {account_name(player_account(player_id(index))), AccountType::player, -amount},
            {account_name(escrow_account("order-" + std::to_string(index % 9'973))),
             AccountType::escrow, amount},
        };
        break;
      }
    }

    const LedgerError error = ledger.post(tx);
    if (error != LedgerError::none) {
      check(false, "every generated transaction is accepted");
      std::cerr << "  first rejection at index " << index << " with "
                << name(error) << '\n';
      return 1;
    }
    ++accepted;

    if ((index + 1) % kSampleEvery == 0) {
      if (ledger.total() != 0) conserved_every_sample = false;

      const std::int64_t mint_balance = ledger.balance(mint);
      if (mint_balance > previous_mint_balance) mint_monotonic = false;
      previous_mint_balance = mint_balance;

      if (-mint_balance > kSupplyCap) supply_cap_held = false;
    }
  }

  const auto elapsed = std::chrono::steady_clock::now() - started;

  check(accepted == kTransactions, "all one million transactions posted");
  check(ledger.size() == kTransactions, "the ledger holds exactly one million rows");
  check(conserved_every_sample,
        "the whole ledger sums to zero at every 10,000-transaction sample");
  check(ledger.total() == 0, "the whole ledger sums to zero at the end");
  check(mint_monotonic, "system:mint only ever goes more negative");
  check(-ledger.balance(mint) == minted,
        "the mint balance equals the minted total");
  check(supply_cap_held && minted <= kSupplyCap,
        "the minted total never exceeds the supply cap");

  // The index must still fail closed after a million inserts.
  Transaction duplicate;
  duplicate.tx_id = "g10-0";
  duplicate.idem_key = duplicate.tx_id;
  duplicate.type = TxType::weekly_grant;
  duplicate.rows = {
      {mint, AccountType::system, -1},
      {account_name(player_account("p-0")), AccountType::player, 1},
  };
  check(ledger.post(duplicate) == LedgerError::duplicate_tx,
        "a duplicate id is still refused after a million inserts");
  check(ledger.size() == kTransactions, "the refused duplicate appended nothing");

  // Unbalanced rows are still refused under load.
  Transaction unbalanced;
  unbalanced.tx_id = "g10-unbalanced";
  unbalanced.idem_key = unbalanced.tx_id;
  unbalanced.type = TxType::weekly_grant;
  unbalanced.rows = {
      {mint, AccountType::system, -100},
      {account_name(player_account("p-0")), AccountType::player, 99},
  };
  check(ledger.post(unbalanced) == LedgerError::unbalanced,
        "an unbalanced transaction is still refused under load");
  check(ledger.size() == kTransactions, "the refused unbalanced tx appended nothing");

  // Conservation by account: sum every account's derived balance. This is a
  // stronger statement than total(), which sums rows directly.
  std::map<std::string, std::int64_t> by_account;
  for (const Transaction& tx : ledger.transactions()) {
    for (const LedgerRow& row : tx.rows) by_account[row.account] += row.delta;
  }
  std::int64_t account_sum = 0;
  for (const auto& [account, balance] : by_account) {
    (void)account;
    account_sum += balance;
  }
  check(account_sum == 0, "the sum of every account balance is zero");
  check(by_account.count(treasury) == 0,
        "no transaction shape in this gate touches the treasury");

  // A sample of derived balances must equal the map built by full rescan.
  std::size_t mismatches = 0;
  std::size_t checked = 0;
  for (std::size_t index = 0; index < 100; ++index) {
    const std::string account = account_name(player_account("p-" + std::to_string(index)));
    if (ledger.balance(account) != by_account[account]) ++mismatches;
    ++checked;
  }
  check(checked == 100 && mismatches == 0,
        "every sampled account balance equals a full row rescan");

  const auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
  std::cout << "G10 posted " << kTransactions << " transactions in " << elapsed_ms
            << " ms, minted " << minted << " pokoins, ledger total "
            << ledger.total() << '\n';

  if (failures != 0) {
    std::cout << failures << " G10 check(s) FAILED\n";
    return 1;
  }
  std::cout << "G10 ledger conservation under load passed\n";
  return 0;
}
