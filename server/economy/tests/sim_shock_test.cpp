// SIM-06 acceptance: scheduled shocks parse, scale the week, leave the RNG
// stream alone and move the economy the way the shock type predicts.
#include "poko/economy/sim/deviation.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void check(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << "SIM-06 acceptance failed: " << message << '\n';
    std::exit(1);
  }
}

constexpr std::string_view kBase =
    "version=1\nseed=0xC0FFEE\nweeks=52\n"
    "agents.casual=40\nagents.active=20\nagents.developer=5\n"
    "agents.trader=6\nagents.farmer=3\nagents.whale=2\nagents.sinker=5\n"
    "rules.weeklyGrant=1500\nrules.payoutPer2Min=5\nrules.tax=15\n"
    "rules.supplyCap=100000000\nrules.antiFarmStrength=50\n";

poko::economy::sim::Scenario base_scenario() {
  const auto parsed = poko::economy::sim::parse_scenario(kBase);
  check(parsed.ok(), "base scenario parses");
  return parsed.scenario;
}

}  // namespace

int main() {
  using namespace poko::economy;
  using namespace poko::economy::sim;

  // Parsing.
  {
    const auto parsed = parse_scenario(
        std::string(kBase) + "event=12:viralGame:150:3\nevent=30:farmWave:200\n");
    check(parsed.ok(), "event lines parse");
    check(parsed.scenario.events.size() == 2, "both events are kept");
    check(parsed.scenario.events[0].week == 12 &&
              parsed.scenario.events[0].type == ShockType::viral_game &&
              parsed.scenario.events[0].magnitude_percent == 150 &&
              parsed.scenario.events[0].duration_weeks == 3,
          "first event fields parse");
    check(parsed.scenario.events[1].duration_weeks == 1,
          "duration defaults to one week");
    check(shock_end_week(parsed.scenario.events[0]) == 14,
          "a three week shock ends on week 14");
  }
  check(!parse_scenario(std::string(kBase) + "event=12:meteorStrike:150\n").ok(),
        "unknown shock types fail closed");
  check(!parse_scenario(std::string(kBase) + "event=12:viralGame\n").ok(),
        "a missing magnitude fails closed");
  check(!parse_scenario(std::string(kBase) + "event=12:viralGame:150:3:9\n").ok(),
        "trailing fields fail closed");
  check(!parse_scenario(std::string(kBase) + "event=99:viralGame:150\n").ok(),
        "an event past the last week fails closed");
  check(!parse_scenario(std::string(kBase) + "event=12:viralGame:5000\n").ok(),
        "an out of range magnitude fails closed");

  // Context maths.
  {
    const std::vector<ShockEvent> viral{{12, ShockType::viral_game, 150, 3}};
    check(!shock_context(viral, 11, 50).active, "no shock before the start week");
    check(shock_context(viral, 12, 50).mint_percent == 250,
          "viral game raises minting");
    check(shock_context(viral, 14, 50).active, "the last covered week is active");
    check(!shock_context(viral, 15, 50).active, "the shock ends on schedule");

    const std::vector<ShockEvent> farm{{5, ShockType::farm_wave, 200, 1}};
    check(shock_context(farm, 5, 0).farm_mint_percent == 300,
          "an undefended farm wave lands in full");
    check(shock_context(farm, 5, 100).farm_mint_percent == 100,
          "full anti-farm strength absorbs the wave");
    check(shock_context(farm, 5, 50).farm_mint_percent == 200,
          "half strength halves the wave");
    check(shock_context(farm, 5, 50).mint_percent == 100,
          "a farm wave does not move honest minting");

    const std::vector<ShockEvent> outage{{9, ShockType::sink_outage, 100, 2}};
    check(shock_context(outage, 9, 50).sink_percent == 0,
          "a full outage stops the sinks");
    check(shock_context(outage, 10, 50).sink_percent == 0,
          "the outage covers its whole duration");
  }
  check(scale_percent(1000, 100) == 1000, "scaling by 100 percent is identity");
  check(scale_percent(1000, 250) == 2500, "scaling rounds half up");
  check(scale_percent(0, 250) == 0, "scaling zero stays zero");
  check(scale_percent(-5, 250) == 0, "negative amounts clamp to zero");

  // An event-free scenario is untouched by SIM-06.
  const Scenario base = base_scenario();
  const SimulationResult baseline = run_scenario(base);
  const SimulationResult baseline_again = run_scenario(base);
  check(baseline.completed, "baseline completes");
  check(baseline.final_balances == baseline_again.final_balances,
        "an event-free scenario still replays exactly");
  for (const WeekRecord& week : baseline.weeks) {
    check(!week.shock.active, "no week is shocked without events");
  }
  const Metrics baseline_metrics = calculate_metrics(baseline);

  // Viral game.
  {
    Scenario viral = base;
    viral.events.push_back({12, ShockType::viral_game, 150, 3});
    const SimulationResult result = run_scenario(viral);
    check(result.completed, "a shocked run still completes");
    check(result.conserved && result.totals.conservation_total == 0,
          "conservation holds through a shock");
    check(run_scenario(viral).final_balances == result.final_balances,
          "a shocked run replays exactly");
    check(result.weeks[11].shock.active && result.weeks[13].shock.active,
          "the shock covers weeks 12 to 14");
    check(!result.weeks[14].shock.active, "week 15 is clear again");
    const Metrics metrics = calculate_metrics(result);
    const Deviation deviation = deviation_between(baseline_metrics, metrics);
    check(matches_expectation(ShockType::viral_game, deviation),
          "a viral game mints and grows supply");
    check(metrics.min_rate >= kRateFloor && metrics.max_rate <= kRateCeiling,
          "the rate stays clamped through a viral game");
    check(weekly_mint_recovers(baseline, result, 14, 8, 0.35),
          "weekly minting returns to the baseline band within 8 weeks");
  }

  // Farm wave, and the anti-farm knob that absorbs it.
  {
    Scenario wave = base;
    wave.anti_farm_strength = 0;
    wave.events.push_back({30, ShockType::farm_wave, 200, 2});
    const Scenario quiet = without_events(wave);
    const Metrics quiet_metrics = calculate_metrics(run_scenario(quiet));
    const SimulationResult result = run_scenario(wave);
    check(result.completed && result.conserved, "a farm wave run completes");
    const Deviation deviation =
        deviation_between(quiet_metrics, calculate_metrics(result));
    check(matches_expectation(ShockType::farm_wave, deviation),
          "an undefended farm wave mints more");

    Scenario defended = wave;
    defended.anti_farm_strength = 100;
    const Metrics defended_quiet =
        calculate_metrics(run_scenario(without_events(defended)));
    const Deviation defended_deviation =
        deviation_between(defended_quiet, calculate_metrics(run_scenario(defended)));
    check(defended_deviation.minted_change == 0.0,
          "full anti-farm strength absorbs the wave completely");
  }

  // Sink outage.
  {
    Scenario outage = base;
    outage.events.push_back({20, ShockType::sink_outage, 100, 4});
    const SimulationResult result = run_scenario(outage);
    check(result.completed && result.conserved, "a sink outage run completes");
    const Deviation deviation =
        deviation_between(baseline_metrics, calculate_metrics(result));
    check(matches_expectation(ShockType::sink_outage, deviation),
          "an outage drains less and leaves more in circulation");
    for (std::size_t index = 19; index < 23; ++index) {
      check(result.weeks[index].totals.sunk == 0,
            "nothing is sunk during a full outage");
    }
  }

  std::cout << "SIM-06 acceptance passed\n";
  return 0;
}
