// SIM-01: economy simulator core over the production ledger and rate code.
// The simulator does not own a fake balance model: it posts real economy
// Transaction objects and derives every total from the append-only ledger rows.
#pragma once

#include "poko/economy/ledger.hpp"
#include "poko/economy/rate.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy::sim {

struct LedgerTotals {
  std::int64_t minted = 0;
  std::int64_t spent = 0;
  std::int64_t sunk = 0;
  std::int64_t circulating_supply = 0;
  std::int64_t conservation_total = 0;
  std::size_t transactions = 0;
  bool operator==(const LedgerTotals&) const = default;
};

[[nodiscard]] inline bool starts_with(std::string_view value,
                                      std::string_view prefix) {
  return value.size() >= prefix.size() &&
         value.substr(0, prefix.size()) == prefix;
}

// Adds one posted transaction's rows to the running mint/spend/sink totals.
inline void accumulate(LedgerTotals& totals, const Transaction& tx) {
  for (const LedgerRow& row : tx.rows) {
    if (row.account == "system:mint" && row.delta < 0) {
      totals.minted += -row.delta;
    }
    if (row.account == "void" && row.delta > 0) {
      totals.sunk += row.delta;
    }
    if (starts_with(row.account, "player:") && row.delta < 0) {
      totals.spent += -row.delta;
    }
    totals.conservation_total += row.delta;
  }
  totals.circulating_supply = totals.minted - totals.sunk;
  ++totals.transactions;
}

// Full scan of the ledger; the independent cross-check for the running totals.
[[nodiscard]] inline LedgerTotals totals_for(const Ledger& ledger) {
  LedgerTotals totals;
  for (const Transaction& tx : ledger.transactions()) accumulate(totals, tx);
  return totals;
}

[[nodiscard]] inline LedgerTotals delta(LedgerTotals before,
                                        LedgerTotals after) {
  return LedgerTotals{after.minted - before.minted,
                      after.spent - before.spent,
                      after.sunk - before.sunk,
                      after.circulating_supply,
                      after.conservation_total,
                      after.transactions - before.transactions};
}

[[nodiscard]] inline double gini_for_balances(std::vector<std::int64_t> balances) {
  if (balances.empty()) return kTargetGini;
  std::sort(balances.begin(), balances.end());
  long double weighted = 0.0L;
  long double sum = 0.0L;
  for (std::size_t index = 0; index < balances.size(); ++index) {
    const long double value = static_cast<long double>(std::max<std::int64_t>(0, balances[index]));
    weighted += static_cast<long double>(index + 1) * value;
    sum += value;
  }
  if (sum <= 0.0L) return 0.0;
  const long double n = static_cast<long double>(balances.size());
  const long double gini = (2.0L * weighted) / (n * sum) - (n + 1.0L) / n;
  return static_cast<double>(std::clamp(gini, 0.0L, 1.0L));
}

class SharedLedgerCore {
 public:
  [[nodiscard]] LedgerError post(const Transaction& tx) {
    const LedgerError error = ledger_.post(tx);
    if (error == LedgerError::none) accumulate(running_, tx);
    return error;
  }

  [[nodiscard]] bool post_or_reject(const Transaction& tx) {
    return post(tx) == LedgerError::none;
  }

  [[nodiscard]] std::int64_t balance(std::string_view account) const {
    return ledger_.balance(account);
  }

  // O(1): the running totals maintained as transactions post.
  [[nodiscard]] const LedgerTotals& totals() const { return running_; }

  // O(n): rescans the ledger and compares with the running totals.
  [[nodiscard]] bool totals_consistent() const {
    return totals_for(ledger_) == running_;
  }

  [[nodiscard]] bool conserved() const { return ledger_.total() == 0; }

  [[nodiscard]] const Ledger& ledger() const { return ledger_; }

 private:
  Ledger ledger_;
  LedgerTotals running_;
};

[[nodiscard]] inline RateInputs rate_inputs_from(LedgerTotals weekly,
                                                 double gini,
                                                 std::int64_t supply_cap = kSupplyCap) {
  RateInputs inputs;
  inputs.spent_7d = weekly.spent;
  inputs.minted_7d = weekly.minted;
  inputs.to_void_7d = weekly.sunk;
  inputs.gini = gini;
  inputs.supply = weekly.circulating_supply;
  inputs.cap = supply_cap;
  return inputs;
}

}  // namespace poko::economy::sim
