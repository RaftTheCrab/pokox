// ECO-01: balanced append-only ledger and the mint builders.
#include "poko/economy/ledger.hpp"

#include <array>
#include <utility>

namespace poko::economy {

namespace {

std::string key_of(const Transaction& tx) { return tx.tx_id; }

}  // namespace

std::string_view name(AccountType type) {
  static constexpr std::array<std::string_view, 5> kNames{
      "player", "developer", "system", "void", "escrow"};
  const auto index = static_cast<std::size_t>(type);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string account_name(const Account& account) {
  switch (account.type) {
    case AccountType::player:
      return "player:" + account.id;
    case AccountType::developer:
      return "developer:" + account.id;
    case AccountType::system:
      return "system:" + account.id;
    case AccountType::void_account:
      return "void";
    case AccountType::escrow:
      return "escrow:" + account.id;
  }
  return {};
}

Account player_account(std::string id) {
  return {AccountType::player, std::move(id)};
}

Account developer_account(std::string id) {
  return {AccountType::developer, std::move(id)};
}

Account system_account(std::string id) {
  return {AccountType::system, std::move(id)};
}

Account void_account() { return {AccountType::void_account, {}}; }

Account escrow_account(std::string id) {
  return {AccountType::escrow, std::move(id)};
}

std::string_view name(TxType type) {
  static constexpr std::array<std::string_view, 10> kNames{
      "weekly_grant", "play_payout", "dividend", "asset_buy", "share_buy",
      "share_sell",  "share_refund", "server_rent", "task_reward", "reversal"};
  const auto index = static_cast<std::size_t>(type);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view name(LedgerError error) {
  static constexpr std::array<std::string_view, 6> kNames{
      "none", "empty_tx", "missing_tx_id", "wrong_currency", "unbalanced",
      "duplicate_tx"};
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(LedgerError error) {
  switch (error) {
    case LedgerError::none:
      return {};
    case LedgerError::empty_tx:
      return "A transaction needs at least two rows.";
    case LedgerError::missing_tx_id:
      return "Every transaction needs an id.";
    case LedgerError::wrong_currency:
      return "The ledger holds pokoins or shares only.";
    case LedgerError::unbalanced:
      return "Every transaction must sum to zero.";
    case LedgerError::duplicate_tx:
      return "That transaction id is already in the ledger.";
  }
  return {"Unrecognised ledger error."};
}

std::int64_t Ledger::sum_rows(const Transaction& tx) const {
  std::int64_t sum = 0;
  for (const LedgerRow& row : tx.rows) sum += row.delta;
  return sum;
}

bool is_hard_currency(std::string_view currency) {
  return currency == "pokoins" || currency == "shares";
}

LedgerError Ledger::post(const Transaction& tx) {
  if (tx.tx_id.empty()) return LedgerError::missing_tx_id;
  if (!is_hard_currency(tx.currency)) {
    return LedgerError::wrong_currency;
  }
  if (tx.rows.size() < 2) return LedgerError::empty_tx;
  if (sum_rows(tx) != 0) return LedgerError::unbalanced;
  if (verify(tx.tx_id)) return LedgerError::duplicate_tx;
  transactions_.push_back(tx);
  return LedgerError::none;
}

std::int64_t Ledger::balance(std::string_view account) const {
  std::int64_t sum = 0;
  for (const Transaction& tx : transactions_) {
    for (const LedgerRow& row : tx.rows) {
      if (row.account == account) sum += row.delta;
    }
  }
  return sum;
}

std::int64_t Ledger::total() const {
  std::int64_t sum = 0;
  for (const Transaction& tx : transactions_) sum += sum_rows(tx);
  return sum;
}

bool Ledger::verify(std::string_view tx_id) const {
  for (const Transaction& tx : transactions_) {
    if (tx.tx_id == tx_id) return sum_rows(tx) == 0;
  }
  return false;
}

std::int64_t round_ratio(std::int64_t amount, std::int64_t numerator,
                         std::int64_t denominator) {
  if (denominator == 0) return 0;
  const std::int64_t scaled = amount * numerator;
  if (scaled >= 0) return (scaled + denominator / 2) / denominator;
  return -((-scaled + denominator / 2) / denominator);
}

Transaction make_weekly_grant(std::string_view user_id, std::int64_t rate_milli,
                              std::string_view iso_week, std::uint64_t at) {
  Transaction tx;
  tx.tx_id = "grant:" + std::string(user_id) + ":" + std::string(iso_week);
  tx.type = TxType::weekly_grant;
  tx.idem_key = "weekly_grant:" + std::string(user_id) + ":" +
                std::string(iso_week);
  tx.created_at = at;
  const std::int64_t amount = round_ratio(1500, rate_milli, 1000);
  tx.rows = {
      {account_name(system_account("mint")), AccountType::system, -amount},
      {account_name(player_account(std::string(user_id))), AccountType::player,
       amount},
  };
  return tx;
}

Transaction make_play_payout(std::string_view developer_id, std::int64_t amount,
                             std::string_view session_id, std::string_view bucket,
                             std::uint64_t at) {
  Transaction tx;
  tx.tx_id = "payout:" + std::string(session_id) + ":" + std::string(bucket);
  tx.type = TxType::play_payout;
  tx.idem_key = "play_payout:" + std::string(session_id) + ":" +
                std::string(bucket);
  tx.created_at = at;
  tx.rows = {
      {account_name(system_account("mint")), AccountType::system, -amount},
      {account_name(developer_account(std::string(developer_id))),
       AccountType::developer, amount},
  };
  return tx;
}

}  // namespace poko::economy
