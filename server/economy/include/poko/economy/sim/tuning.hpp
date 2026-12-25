// SIM-08: before/after economy tuning on top of the deterministic simulator.
// Pure model: the Studio ImGui panel renders it; tests drive it without a GUI.
#pragma once

#include "poko/economy/sim/goldens.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy::sim {

// The economy parameters a designer can move from the tuning panel. One knob is
// changed per comparison so an alarm can be attributed to a single cause.
enum class Knob : std::uint8_t {
  weekly_grant,
  payout_per_2min,
  tax_percent,
  anti_farm_strength,
  supply_cap,
};

[[nodiscard]] inline std::string_view name(Knob knob) {
  switch (knob) {
    case Knob::weekly_grant: return "rules.weeklyGrant";
    case Knob::payout_per_2min: return "rules.payoutPer2Min";
    case Knob::tax_percent: return "rules.tax";
    case Knob::anti_farm_strength: return "rules.antiFarmStrength";
    case Knob::supply_cap: return "rules.supplyCap";
  }
  return "rules.weeklyGrant";
}

[[nodiscard]] inline std::int64_t knob_value(const Scenario& scenario,
                                             Knob knob) {
  switch (knob) {
    case Knob::weekly_grant: return scenario.weekly_grant;
    case Knob::payout_per_2min: return scenario.payout_per_2min;
    case Knob::tax_percent: return static_cast<std::int64_t>(scenario.tax_percent);
    case Knob::anti_farm_strength:
      return static_cast<std::int64_t>(scenario.anti_farm_strength);
    case Knob::supply_cap: return scenario.supply_cap;
  }
  return 0;
}

// Returns false when the value is out of the parameter's valid range, so a
// tuning move can never produce a scenario the parser would reject.
[[nodiscard]] inline bool set_knob(Scenario& scenario, Knob knob,
                                   std::int64_t value) {
  switch (knob) {
    case Knob::weekly_grant:
      if (value < 0) return false;
      scenario.weekly_grant = value;
      return true;
    case Knob::payout_per_2min:
      if (value < 0) return false;
      scenario.payout_per_2min = value;
      return true;
    case Knob::tax_percent:
      if (value < 0 || value > 100) return false;
      scenario.tax_percent = static_cast<std::uint32_t>(value);
      return true;
    case Knob::anti_farm_strength:
      if (value < 0 || value > 100) return false;
      scenario.anti_farm_strength = static_cast<std::uint32_t>(value);
      return true;
    case Knob::supply_cap:
      if (value <= 0) return false;
      scenario.supply_cap = value;
      return true;
  }
  return false;
}

struct TuningChange {
  Knob knob = Knob::weekly_grant;
  std::int64_t before_value = 0;
  std::int64_t after_value = 0;
};

enum class TuningVerdict : std::uint8_t { improved, neutral, regressed, broken };

[[nodiscard]] inline std::string_view name(TuningVerdict verdict) {
  switch (verdict) {
    case TuningVerdict::improved: return "improved";
    case TuningVerdict::neutral: return "neutral";
    case TuningVerdict::regressed: return "regressed";
    case TuningVerdict::broken: return "broken";
  }
  return "broken";
}

struct TuningComparison {
  TuningChange change;
  Metrics before;
  Metrics after;
  Deviation deviation;
  TuningVerdict verdict = TuningVerdict::broken;
  bool stageable = false;
  std::vector<std::string> notes;
};

// Apply one knob change to a baseline scenario and keep the rest fixed.
[[nodiscard]] inline bool make_variant(const Scenario& baseline, Knob knob,
                                       std::int64_t value, Scenario& out) {
  out = baseline;
  return set_knob(out, knob, value);
}

[[nodiscard]] inline TuningComparison compare_change(const Scenario& baseline,
                                                     Knob knob,
                                                     std::int64_t new_value) {
  TuningComparison comparison;
  comparison.change = {knob, knob_value(baseline, knob), new_value};

  const SimulationResult before_run = run_scenario(baseline);
  comparison.before = calculate_metrics(before_run);

  Scenario variant;
  if (!make_variant(baseline, knob, new_value, variant)) {
    comparison.notes.emplace_back("value out of range for this parameter");
    comparison.verdict = TuningVerdict::broken;
    return comparison;
  }

  const SimulationResult after_run = run_scenario(variant);
  comparison.after = calculate_metrics(after_run);
  comparison.deviation = deviation_between(comparison.before, comparison.after);

  const bool before_ok = healthy(comparison.before);
  const bool after_ok = healthy(comparison.after);
  const bool new_alarm = !comparison.deviation.new_breaches.empty() ||
                         comparison.deviation.band_worsened;

  if (!after_run.completed || !comparison.after.conserved) {
    comparison.verdict = TuningVerdict::broken;
    comparison.notes.emplace_back("variant did not complete or conserve");
  } else if (new_alarm) {
    comparison.verdict = TuningVerdict::regressed;
    for (const std::string& breach : comparison.deviation.new_breaches) {
      comparison.notes.push_back("new breach: " + breach);
    }
    if (comparison.deviation.band_worsened) {
      comparison.notes.emplace_back("health band worsened");
    }
  } else if (!before_ok && after_ok) {
    comparison.verdict = TuningVerdict::improved;
    comparison.notes.emplace_back("cleared existing alarms without new ones");
  } else {
    comparison.verdict = TuningVerdict::neutral;
    comparison.notes.emplace_back("no new alarms");
  }

  // Spec 19: stage a change only when alarms clear without new ones.
  comparison.stageable = comparison.verdict == TuningVerdict::improved ||
                         comparison.verdict == TuningVerdict::neutral;
  return comparison;
}

// A stageable change should be committed as a new CI golden so the regression it
// fixes cannot return. This renders the canonical scenario text for that file.
[[nodiscard]] inline std::string stage_as_golden(const Scenario& baseline,
                                                 const TuningComparison& c) {
  Scenario variant;
  if (!make_variant(baseline, c.change.knob, c.change.after_value, variant)) {
    return {};
  }
  return scenario_to_text(variant);
}

}  // namespace poko::economy::sim
