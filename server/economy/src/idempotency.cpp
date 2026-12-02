// ECO-02: idempotency keys, materialized balances and reconciliation.
#include "poko/economy/idempotency.hpp"

#include <array>
#include <utility>

namespace poko::economy {

std::string_view name(PostResult result) {
  static constexpr std::array<std::string_view, 3> kNames{"applied", "duplicate",
                                                          "rejected"};
  const auto index = static_cast<std::size_t>(result);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

PostResult IdempotentLedger::post_once(const Transaction& tx) {
  if (!tx.idem_key.empty() && idem_keys_.contains(tx.idem_key)) {
    return PostResult::duplicate;
  }
  if (ledger_.post(tx) != LedgerError::none) return PostResult::rejected;
  if (!tx.idem_key.empty()) idem_keys_.insert(tx.idem_key);
  for (const LedgerRow& row : tx.rows) balances_[row.account] += row.delta;
  ++applied_;
  return PostResult::applied;
}

std::int64_t IdempotentLedger::balance(std::string_view account) const {
  const auto found = balances_.find(std::string(account));
  return found == balances_.end() ? 0 : found->second;
}

std::unordered_map<std::string, std::int64_t> IdempotentLedger::derived() const {
  std::unordered_map<std::string, std::int64_t> sum;
  for (const Transaction& tx : ledger_.transactions()) {
    for (const LedgerRow& row : tx.rows) sum[row.account] += row.delta;
  }
  return sum;
}

ReconcileReport IdempotentLedger::reconcile() const {
  const auto ledger_sum = derived();
  ReconcileReport report;
  std::unordered_set<std::string> seen;
  for (const auto& pair : ledger_sum) seen.insert(pair.first);
  for (const auto& pair : balances_) seen.insert(pair.first);
  report.checked_accounts = seen.size();
  for (const std::string& account : seen) {
    const auto from_ledger = ledger_sum.find(account);
    const auto from_cache = balances_.find(account);
    const std::int64_t expected =
        from_ledger == ledger_sum.end() ? 0 : from_ledger->second;
    const std::int64_t actual =
        from_cache == balances_.end() ? 0 : from_cache->second;
    if (expected != actual) report.mismatched_accounts.push_back(account);
  }
  return report;
}

ReconcileReport IdempotentLedger::rebuild() {
  const ReconcileReport report = reconcile();
  balances_ = derived();
  return report;
}

std::string weekly_grant_key(std::string_view user_id,
                             std::string_view iso_week) {
  return "weekly_grant:" + std::string(user_id) + ":" + std::string(iso_week);
}

std::string play_payout_key(std::string_view session_id,
                            std::string_view bucket) {
  return "play_payout:" + std::string(session_id) + ":" + std::string(bucket);
}

std::string asset_buy_key(std::string_view order_id) {
  return "asset_buy:" + std::string(order_id);
}

}  // namespace poko::economy
