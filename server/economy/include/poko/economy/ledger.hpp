// ECO-01: the Pokoins ledger (spec 09). Append-only balanced transactions:
// for every tx_id the rows sum to zero across player, developer, system, void
// and escrow accounts. Balances are derived from the rows; the whole ledger
// sums to zero because every mint debits system:mint.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace poko::economy {

// GAME-03: buns are the local game currency. They never enter this ledger —
// the local loop has no row here and no conversion path — so only the two hard
// currencies below are postable.
inline constexpr std::string_view kSoftCurrency = "buns";
[[nodiscard]] bool is_hard_currency(std::string_view currency);

enum class AccountType : std::uint8_t {
  player,
  developer,
  system,
  void_account,
  escrow,
};

std::string_view name(AccountType type);

struct Account {
  AccountType type = AccountType::player;
  std::string id;
};

// "player:p-1", "developer:d-1", "system:mint", "system:treasury", "void",
// "escrow:order-9".
std::string account_name(const Account& account);

Account player_account(std::string id);
Account developer_account(std::string id);
Account system_account(std::string id);
Account void_account();
Account escrow_account(std::string id);

enum class TxType : std::uint8_t {
  weekly_grant,
  play_payout,
  dividend,
  asset_buy,
  share_buy,
  share_sell,
  share_refund,
  server_rent,
  task_reward,
  reversal,
};

std::string_view name(TxType type);

enum class LedgerError : std::uint8_t {
  none,
  empty_tx,
  missing_tx_id,
  wrong_currency,
  unbalanced,
  duplicate_tx,
};

std::string_view name(LedgerError error);
std::string_view studio_explanation(LedgerError error);

struct LedgerRow {
  std::string account;
  AccountType account_type = AccountType::player;
  std::int64_t delta = 0;
};

struct Transaction {
  std::string tx_id;
  TxType type = TxType::weekly_grant;
  std::string currency = "pokoins";
  std::string idem_key;
  std::uint64_t created_at = 0;
  std::vector<LedgerRow> rows;
};

// The hard supply cap from spec 09.
inline constexpr std::int64_t kSupplyCap = 100'000'000;

class Ledger {
 public:
  LedgerError post(const Transaction& tx);

  // Capacity planning for imports, replays and the G10 load gate. This changes
  // allocation only; the append-only ordering and validation path stay exact.
  void reserve(std::size_t transaction_count) {
    transactions_.reserve(transaction_count);
    transaction_ids_.reserve(transaction_count);
  }

  [[nodiscard]] std::int64_t balance(std::string_view account) const;
  [[nodiscard]] std::int64_t total() const;
  [[nodiscard]] bool verify(std::string_view tx_id) const;
  [[nodiscard]] std::size_t size() const { return transactions_.size(); }
  [[nodiscard]] const std::vector<Transaction>& transactions() const {
    return transactions_;
  }

  // Sum of every row's delta for one account, in row order.
  [[nodiscard]] std::int64_t sum_rows(const Transaction& tx) const;

 private:
  std::vector<Transaction> transactions_;
  std::unordered_set<std::string> transaction_ids_;
};

// Round half up.
std::int64_t round_ratio(std::int64_t amount, std::int64_t numerator,
                         std::int64_t denominator);

// 1500 x R for an ISO week; `rate_milli` is R in thousandths.
Transaction make_weekly_grant(std::string_view user_id, std::int64_t rate_milli,
                              std::string_view iso_week, std::uint64_t at);

// play_payout stays whole with the developer.
Transaction make_play_payout(std::string_view developer_id, std::int64_t amount,
                             std::string_view session_id, std::string_view bucket,
                             std::uint64_t at);

}  // namespace poko::economy
