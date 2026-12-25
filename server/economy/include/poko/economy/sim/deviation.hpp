// SIM-06: measure a shocked run against its own event-free baseline and check
// the deviation points the way the shock type predicts.
#pragma once

#include "poko/economy/sim/metrics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace poko::economy::sim {

struct Deviation {
  double minted_change = 0.0;
  double spent_change = 0.0;
  double sunk_change = 0.0;
  double supply_change = 0.0;
  double gini_change = 0.0;
  double velocity_change = 0.0;
  double sink_share_change = 0.0;
  double min_rate_change = 0.0;
  double max_rate_change = 0.0;
  std::vector<std::string> new_breaches;
  bool band_worsened = false;
};

[[nodiscard]] inline double relative_change(std::int64_t before,
                                            std::int64_t after) {
  if (before == 0) return after == 0 ? 0.0 : 1.0;
  return (static_cast<double>(after) - static_cast<double>(before)) /
         std::fabs(static_cast<double>(before));
}

[[nodiscard]] inline Deviation deviation_between(const Metrics& baseline,
                                                 const Metrics& shocked) {
  Deviation deviation;
  deviation.minted_change = relative_change(baseline.minted, shocked.minted);
  deviation.spent_change = relative_change(baseline.spent, shocked.spent);
  deviation.sunk_change = relative_change(baseline.sunk, shocked.sunk);
  deviation.supply_change =
      relative_change(baseline.circulating_supply, shocked.circulating_supply);
  deviation.gini_change = shocked.gini - baseline.gini;
  deviation.velocity_change = shocked.velocity - baseline.velocity;
  deviation.sink_share_change = shocked.sink_share - baseline.sink_share;
  deviation.min_rate_change = shocked.min_rate - baseline.min_rate;
  deviation.max_rate_change = shocked.max_rate - baseline.max_rate;
  for (const std::string& breach : shocked.breaches) {
    const bool known = std::find(baseline.breaches.begin(),
                                 baseline.breaches.end(),
                                 breach) != baseline.breaches.end();
    if (!known) deviation.new_breaches.push_back(breach);
  }
  deviation.band_worsened =
      static_cast<unsigned>(shocked.band) > static_cast<unsigned>(baseline.band);
  return deviation;
}

// The direction each shock must move the economy. A shock that does not move
// the numbers is a simulator bug, not a calm economy.
[[nodiscard]] inline bool matches_expectation(ShockType type,
                                              const Deviation& deviation) {
  switch (type) {
    case ShockType::viral_game:
      return deviation.minted_change > 0.05 && deviation.supply_change > 0.0;
    case ShockType::farm_wave:
      return deviation.minted_change > 0.0;
    case ShockType::sink_outage:
      return deviation.sunk_change < -0.05 && deviation.supply_change > 0.0;
    case ShockType::none:
      return deviation.minted_change == 0.0 && deviation.spent_change == 0.0 &&
             deviation.sunk_change == 0.0;
  }
  return false;
}

// Spec 19: weekly minting must come back to the baseline band within a window
// of the shock ending. Compares the per-week mint of the two runs.
[[nodiscard]] inline bool weekly_mint_recovers(const SimulationResult& baseline,
                                               const SimulationResult& shocked,
                                               std::uint32_t end_week,
                                               std::uint32_t window_weeks,
                                               double tolerance) {
  if (baseline.weeks.size() != shocked.weeks.size()) return false;
  for (std::uint32_t week = end_week + 1;
       week <= end_week + window_weeks && week <= baseline.weeks.size(); ++week) {
    const std::size_t index = week - 1;
    const double change = relative_change(baseline.weeks[index].totals.minted,
                                          shocked.weeks[index].totals.minted);
    if (std::fabs(change) <= tolerance) return true;
  }
  return false;
}

}  // namespace poko::economy::sim
