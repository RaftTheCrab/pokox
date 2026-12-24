// SIM-08 acceptance: before/after tuning compares cleanly, blocks regressions,
// stages safe changes and feeds the Studio panel view-model.
#include "poko/economy/sim/tuning.hpp"
#include "../../../studio/windows/simulator/tuning/tuning_panel.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void check(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << "SIM-08 acceptance failed: " << message << '\n';
    std::exit(1);
  }
}

}  // namespace

int main() {
  using namespace poko::economy::sim;
  namespace studio = poko::studio::simulator;

  const Scenario baseline = parse_scenario(kGoldenBaseRules).scenario;

  // A no-op change: same value in, neutral and stageable, nothing moves.
  {
    const TuningComparison same =
        compare_change(baseline, Knob::weekly_grant, baseline.weekly_grant);
    check(same.verdict == TuningVerdict::neutral, "an identical value is neutral");
    check(same.stageable, "a neutral change is stageable");
    check(same.deviation.new_breaches.empty(), "a no-op raises no new breach");
    check(same.deviation.minted_change == 0.0, "a no-op mints the same amount");
  }

  // Out-of-range values are rejected before a run, not silently clamped.
  {
    const TuningComparison bad = compare_change(baseline, Knob::tax_percent, 150);
    check(bad.verdict == TuningVerdict::broken, "an illegal tax is broken");
    check(!bad.stageable, "a broken change cannot be staged");
  }

  // A large grant hike mints far more currency; the deviation must register it.
  {
    const TuningComparison hot =
        compare_change(baseline, Knob::weekly_grant, baseline.weekly_grant * 4);
    check(hot.after.minted > hot.before.minted, "a grant hike mints more");
    check(hot.deviation.minted_change > 0.10, "the deviation sees the hike");
    check(hot.verdict == TuningVerdict::regressed ||
              hot.verdict == TuningVerdict::neutral ||
              hot.verdict == TuningVerdict::improved,
          "a completed hike is classified, not broken");
    if (!hot.deviation.new_breaches.empty() || hot.deviation.band_worsened) {
      check(hot.verdict == TuningVerdict::regressed,
            "a new alarm means the change regressed");
      check(!hot.stageable, "a regression is not stageable");
    }
  }

  // Verdict and stageability agree for every knob without throwing.
  for (const Knob knob : {Knob::weekly_grant, Knob::payout_per_2min,
                          Knob::tax_percent, Knob::anti_farm_strength,
                          Knob::supply_cap}) {
    const TuningComparison c =
        compare_change(baseline, knob, knob_value(baseline, knob));
    check(c.verdict == TuningVerdict::neutral,
          "an unchanged knob is neutral");
    check(c.stageable, "an unchanged knob stays stageable");
    const std::string golden = stage_as_golden(baseline, c);
    check(!golden.empty(), "a stageable change renders a golden fixture");
    const ScenarioParseResult reparsed = parse_scenario(golden);
    check(reparsed.ok(), "the staged golden parses back");
    check(reparsed.scenario.weekly_grant == baseline.weekly_grant,
          "the staged golden round-trips the parameters");
  }

  // The Studio panel view-model reflects the comparison.
  {
    const TuningComparison c =
        compare_change(baseline, Knob::tax_percent, baseline.tax_percent);
    const studio::TuningPanelState state = studio::build_panel_state(c);
    check(state.has_result, "the panel has a result to draw");
    check(state.rows.size() == 6, "the panel lists every tracked metric");
    check(state.stageable == c.stageable, "the panel mirrors stageability");
    check(state.verdict == c.verdict, "the panel mirrors the verdict");
    check(!state.notes.empty(), "the panel shows at least one note");
  }

  std::cout << "SIM-08 tuning comparison passed\n";
  return 0;
}
