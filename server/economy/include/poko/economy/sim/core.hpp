// SIM-01: economy simulator core over the production ledger and rate code.
// The simulator does not own a fake balance model: it posts real economy
// Transaction objects and derives every total from the append-only ledger rows.
#pragma once

#include "poko/economy/ledger.hpp"
#include "poko/economy/rate.hpp"

#include <algorithm>
#include <cmath>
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
};

[[nodiscard]] inline bool starts_with(std::string_view value,
                                      std::string_view prefix) {
  return value.size() >= prefix.size() &&
         value.substr(0, prefix.size()) == prefix;
}

[[nodiscard]] inline LedgerTotals totals_for(const Ledger& ledger) {
  LedgerTotals totals;
  totals.transactions = ledger.size();
  for (const Transaction& tx : ledger.transactions()) {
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
    }
  }
  totals.circulating_supply = totals.minted - totals.sunk;
  totals.conservation_total = ledger.total();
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
  [[nodiscard]] LedgerError post(const Transaction& tx) { return ledger_.post(tx); }

  [[nodiscard]] bool post_or_reject(const Transaction& tx) {
    return ledger_.post(tx) == LedgerError::none;
  }

  [[nodiscard]] std::int64_t balance(std::string_view account) const {
    return ledger_.balance(account);
  }

  [[nodiscard]] LedgerTotals totals() const { return totals_for(ledger_); }

  [[nodiscard]] bool conserved() const { return ledger_.total() == 0; }

  [[nodiscard]] const Ledger& ledger() const { return ledger_; }

 private:
  Ledger ledger_;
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
