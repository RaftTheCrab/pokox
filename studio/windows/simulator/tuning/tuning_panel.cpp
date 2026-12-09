// SIM-08: view-model construction for the tuning panel, split from the ImGui
// draw code so the formatting is covered by the headless unit test.
#include "tuning_panel.hpp"

#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>

namespace poko::studio::simulator {

namespace {

std::string fixed(double value, int precision) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::fixed << std::setprecision(precision) << value;
  return out.str();
}

}  // namespace

std::string format_rate(double value) { return fixed(value, 3); }

std::string format_ratio(double value) { return fixed(value, 3); }

TuningPanelState build_panel_state(
    const economy::sim::TuningComparison& comparison) {
  using economy::sim::Metrics;
  TuningPanelState state;
  state.knob = comparison.change.knob;
  state.candidate_value = comparison.change.after_value;
  state.has_result = true;
  state.verdict = comparison.verdict;
  state.stageable = comparison.stageable;
  state.notes = comparison.notes;

  const Metrics& before = comparison.before;
  const Metrics& after = comparison.after;
  const auto row = [&state](std::string label, std::string a, std::string b,
                            bool worse) {
    state.rows.push_back({std::move(label), std::move(a), std::move(b), worse});
  };
  row("velocity", format_ratio(before.velocity), format_ratio(after.velocity),
      comparison.deviation.velocity_change < 0.0);
  row("sink share", format_ratio(before.sink_share),
      format_ratio(after.sink_share), comparison.deviation.sink_share_change < 0.0);
  row("gini", format_ratio(before.gini), format_ratio(after.gini),
      comparison.deviation.gini_change > 0.0);
  row("min rate", format_rate(before.min_rate), format_rate(after.min_rate),
      comparison.deviation.min_rate_change < 0.0);
  row("max rate", format_rate(before.max_rate), format_rate(after.max_rate),
      comparison.deviation.max_rate_change > 0.0);
  row("band", std::string(economy::sim::name(before.band)),
      std::string(economy::sim::name(after.band)),
      comparison.deviation.band_worsened);
  return state;
}

}  // namespace poko::studio::simulator
