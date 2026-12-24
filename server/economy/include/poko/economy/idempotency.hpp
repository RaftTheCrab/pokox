// ECO-02: idempotent posting and materialized balances (spec 09). A unique
// idempotency key (weekly grant, play bucket, order id) makes retries safe;
// balances are materialized on apply and reconcile against the append-only
// ledger.
#pragma once

#include "poko/economy/ledger.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace poko::economy {

enum class PostResult : std::uint8_t { applied, duplicate, rejected };

std::string_view name(PostResult result);

struct ReconcileReport {
  std::size_t checked_accounts = 0;
  std::vector<std::string> mismatched_accounts;

  [[nodiscard]] bool clean() const { return mismatched_accounts.empty(); }
};

class IdempotentLedger {
 public:
  explicit IdempotentLedger(Ledger& ledger) : ledger_(ledger) {}

  // Posts once per idempotency key; a reused key is a duplicate and a rejected
  // transaction records nothing.
  PostResult post_once(const Transaction& tx);

  [[nodiscard]] std::int64_t balance(std::string_view account) const;
  [[nodiscard]] std::size_t applied() const { return applied_; }

  // Compare materialized balances with the ledger rows.
  [[nodiscard]] ReconcileReport reconcile() const;
  // Overwrite materialized balances that disagree with the ledger rows.
  ReconcileReport rebuild();

 private:
  [[nodiscard]] std::unordered_map<std::string, std::int64_t> derived() const;

  Ledger& ledger_;
  std::unordered_set<std::string> idem_keys_;
  std::unordered_map<std::string, std::int64_t> balances_;
  std::size_t applied_ = 0;
};

std::string weekly_grant_key(std::string_view user_id,
                             std::string_view iso_week);
std::string play_payout_key(std::string_view session_id, std::string_view bucket);
std::string asset_buy_key(std::string_view order_id);

}  // namespace poko::economy
