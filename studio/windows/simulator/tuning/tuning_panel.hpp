// SIM-08: the Studio ImGui tuning panel. It is a thin view over the pure
// poko::economy::sim tuning model; all economy logic lives in the server
// library so the panel can be built out and the maths tested without a GUI.
#pragma once

#include "poko/economy/sim/tuning.hpp"

#include <string>
#include <vector>

namespace poko::studio::simulator {

// A single row shown in the before/after table.
struct MetricRow {
  std::string label;
  std::string before;
  std::string after;
  bool worse = false;
};

// The view-model the ImGui panel draws each frame. Building this is pure and
// deterministic; ImGui_DrawTuningPanel (in the .cpp, behind the GUI build) only
// reads it.
struct TuningPanelState {
  economy::sim::Knob knob = economy::sim::Knob::weekly_grant;
  std::int64_t candidate_value = 0;
  bool has_result = false;
  economy::sim::TuningVerdict verdict = economy::sim::TuningVerdict::neutral;
  bool stageable = false;
  std::vector<MetricRow> rows;
  std::vector<std::string> notes;
};

[[nodiscard]] std::string format_rate(double value);
[[nodiscard]] std::string format_ratio(double value);

// Builds the view-model from a comparison. Declared here, defined in the .cpp so
// this header stays dependency-light for the unit test.
[[nodiscard]] TuningPanelState build_panel_state(
    const economy::sim::TuningComparison& comparison);

}  // namespace poko::studio::simulator
