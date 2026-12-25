// SIM-05: aggregate simulation metrics and classify healthy operating bands.
#pragma once

#include "poko/economy/sim/runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace poko::economy::sim {

enum class HealthBand : std::uint8_t { green, amber, red };

[[nodiscard]] inline std::string_view name(HealthBand band) {
  switch (band) {
    case HealthBand::green: return "green";
    case HealthBand::amber: return "amber";
    case HealthBand::red: return "red";
  }
  return "red";
}

struct Metrics {
  std::int64_t minted = 0;
  std::int64_t spent = 0;
  std::int64_t sunk = 0;
  std::int64_t circulating_supply = 0;
  double velocity = 0.0;
  double sink_share = 0.0;
  double gini = 0.0;
  double min_rate = 1.0;
  double max_rate = 1.0;
  HealthBand band = HealthBand::red;
  bool conserved = false;
  bool completed = false;
  std::vector<std::string> breaches;
};

[[nodiscard]] inline HealthBand combine(HealthBand current,
                                        HealthBand candidate) {
  return static_cast<HealthBand>(std::max(static_cast<unsigned>(current),
                                          static_cast<unsigned>(candidate)));
}

[[nodiscard]] inline Metrics calculate_metrics(const SimulationResult& result) {
  Metrics metrics;
  metrics.minted = result.totals.minted;
  metrics.spent = result.totals.spent;
  metrics.sunk = result.totals.sunk;
  metrics.circulating_supply = result.totals.circulating_supply;
  metrics.velocity = metrics.minted > 0
      ? static_cast<double>(metrics.spent) / static_cast<double>(metrics.minted)
      : 0.0;
  metrics.sink_share = metrics.minted > 0
      ? static_cast<double>(metrics.sunk) / static_cast<double>(metrics.minted)
      : 0.0;
  metrics.gini = gini_for_balances(result.final_balances);
  metrics.conserved = result.conserved && result.totals.conservation_total == 0;
  metrics.completed = result.completed;
  if (!result.weeks.empty()) {
    metrics.min_rate = result.weeks.front().rate.rate;
    metrics.max_rate = metrics.min_rate;
    for (const WeekRecord& week : result.weeks) {
      metrics.min_rate = std::min(metrics.min_rate, week.rate.rate);
      metrics.max_rate = std::max(metrics.max_rate, week.rate.rate);
    }
  }

  HealthBand band = HealthBand::green;
  const auto breach = [&metrics, &band](bool condition, HealthBand severity,
                                        std::string reason) {
    if (!condition) return;
    band = combine(band, severity);
    metrics.breaches.push_back(std::move(reason));
  };
  breach(!metrics.completed, HealthBand::red, "scenario did not complete");
  breach(!metrics.conserved, HealthBand::red, "ledger conservation failed");
  breach(metrics.minted <= 0, HealthBand::red, "no currency was minted");
  breach(metrics.velocity < 0.10 || metrics.velocity > 1.25,
         HealthBand::red, "velocity outside 0.10..1.25");
  breach((metrics.velocity < 0.15 || metrics.velocity > 0.90) &&
             metrics.velocity >= 0.10 && metrics.velocity <= 1.25,
         HealthBand::amber, "velocity outside preferred 0.15..0.90");
  breach(metrics.sink_share < 0.15 || metrics.sink_share > 0.90,
         HealthBand::red, "sink share outside 0.15..0.90");
  breach((metrics.sink_share < 0.30 || metrics.sink_share > 0.75) &&
             metrics.sink_share >= 0.15 && metrics.sink_share <= 0.90,
         HealthBand::amber, "sink share outside preferred 0.30..0.75");
  breach(metrics.gini > 0.85, HealthBand::red, "gini exceeds 0.85");
  breach(metrics.gini > 0.70 && metrics.gini <= 0.85,
         HealthBand::amber, "gini exceeds preferred 0.70");
  breach(metrics.min_rate < kRateFloor || metrics.max_rate > kRateCeiling,
         HealthBand::red, "dynamic rate escaped its hard clamp");
  metrics.band = band;
  return metrics;
}

[[nodiscard]] inline bool healthy(const Metrics& metrics) {
  return metrics.band == HealthBand::green && metrics.conserved &&
         metrics.completed;
}

}  // namespace poko::economy::sim
