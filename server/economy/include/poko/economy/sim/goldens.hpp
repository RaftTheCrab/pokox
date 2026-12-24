// SIM-07: deterministic golden scenarios used by CI and Studio.
#pragma once

#include "poko/economy/sim/deviation.hpp"

#include <array>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace poko::economy::sim {

enum class GoldenKind : std::uint8_t { baseline, inflation, deflation };

struct GoldenScenario {
  std::string_view name;
  std::string_view source;
  GoldenKind kind = GoldenKind::baseline;
};

inline constexpr std::string_view kGoldenBaseRules =
    "version=1\nseed=0xC0FFEE\nweeks=52\n"
    "agents.casual=40\nagents.active=20\nagents.developer=5\n"
    "agents.trader=6\nagents.farmer=3\nagents.whale=2\nagents.sinker=5\n"
    "rules.weeklyGrant=1500\nrules.payoutPer2Min=5\nrules.tax=15\n"
    "rules.supplyCap=100000000\nrules.antiFarmStrength=50\n";

inline constexpr std::string_view kGoldenInflation =
    "version=1\nseed=0xC0FFEE\nweeks=52\n"
    "agents.casual=40\nagents.active=20\nagents.developer=5\n"
    "agents.trader=6\nagents.farmer=3\nagents.whale=2\nagents.sinker=5\n"
    "rules.weeklyGrant=1500\nrules.payoutPer2Min=5\nrules.tax=15\n"
    "rules.supplyCap=100000000\nrules.antiFarmStrength=50\n"
    "event=12:viralGame:150:3\n"
    "event=30:farmWave:200:2\n";

inline constexpr std::string_view kGoldenDeflation =
    "version=1\nseed=0xC0FFEE\nweeks=52\n"
    "agents.casual=40\nagents.active=20\nagents.developer=5\n"
    "agents.trader=6\nagents.farmer=3\nagents.whale=2\nagents.sinker=12\n"
    "rules.weeklyGrant=1500\nrules.payoutPer2Min=5\nrules.tax=60\n"
    "rules.supplyCap=100000000\nrules.antiFarmStrength=80\n";

inline constexpr std::array<GoldenScenario, 3> kGoldenScenarios{{
    {"baseline", kGoldenBaseRules, GoldenKind::baseline},
    {"inflation", kGoldenInflation, GoldenKind::inflation},
    {"deflation", kGoldenDeflation, GoldenKind::deflation},
}};

// A locale-independent canonical snapshot. Equality is byte equality, which
// catches changes to weekly totals, rate inputs, RNG consumption and shocks.
[[nodiscard]] inline std::string canonical_snapshot(
    const SimulationResult& result) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::fixed << std::setprecision(3);
  out << "completed=" << result.completed << ";conserved=" << result.conserved
      << ";minted=" << result.totals.minted << ";spent=" << result.totals.spent
      << ";sunk=" << result.totals.sunk
      << ";supply=" << result.totals.circulating_supply << '\n';
  for (const WeekRecord& week : result.weeks) {
    out << week.week << '|' << week.totals.minted << '|'
        << week.totals.spent << '|' << week.totals.sunk << '|'
        << week.totals.circulating_supply << '|' << week.rate.rate << '|'
        << week.rate.raw << '|' << week.rate.velocity << '|'
        << week.rate.gini << '|' << week.rate.sink_share << '|'
        << week.rng_fingerprint << '|' << week.shock.active << '|'
        << week.shock.mint_percent << '|' << week.shock.spend_percent << '|'
        << week.shock.sink_percent << '|' << week.shock.farm_mint_percent
        << '\n';
  }
  out << "balances";
  for (const std::int64_t balance : result.final_balances) out << '|' << balance;
  out << '\n';
  return out.str();
}

struct GoldenRun {
  Scenario scenario;
  SimulationResult result;
  Metrics metrics;
  std::string snapshot;
  bool replay_exact = false;
  bool invariant_pass = false;
};

[[nodiscard]] inline GoldenRun run_golden(const GoldenScenario& golden) {
  GoldenRun run;
  const ScenarioParseResult parsed = parse_scenario(golden.source);
  if (!parsed.ok()) return run;
  run.scenario = parsed.scenario;
  run.result = run_scenario(run.scenario);
  run.metrics = calculate_metrics(run.result);
  run.snapshot = canonical_snapshot(run.result);
  const SimulationResult replay = run_scenario(run.scenario);
  run.replay_exact = run.snapshot == canonical_snapshot(replay);
  run.invariant_pass = run.result.completed && run.metrics.conserved &&
      run.metrics.min_rate >= kRateFloor &&
      run.metrics.max_rate <= kRateCeiling;
  return run;
}

[[nodiscard]] inline bool golden_direction_passes(
    GoldenKind kind, const Metrics& baseline, const Metrics& candidate) {
  switch (kind) {
    case GoldenKind::baseline:
      return candidate.minted > 0 && candidate.spent > 0 && candidate.sunk > 0;
    case GoldenKind::inflation:
      return candidate.minted > baseline.minted &&
             candidate.circulating_supply > baseline.circulating_supply;
    case GoldenKind::deflation:
      return candidate.sink_share > baseline.sink_share &&
             candidate.sunk > baseline.sunk;
  }
  return false;
}

}  // namespace poko::economy::sim
