// SIM-08: the Studio ImGui tuning panel. It is a thin view over the pure
// poko::economy::sim tuning model; all economy logic lives in the server
// library so the panel can be built out and the maths tested without a GUI.
#pragma once

#include "poko/economy/sim/tuning.hpp"

#include <cstdint>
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
// deterministic; draw_tuning_panel only reads it after a comparison.
struct TuningPanelState {
  economy::sim::Knob knob = economy::sim::Knob::weekly_grant;
  std::int64_t candidate_value = 0;
  bool has_result = false;
  economy::sim::TuningVerdict verdict = economy::sim::TuningVerdict::neutral;
  bool stageable = false;
  std::vector<MetricRow> rows;
  std::vector<std::string> notes;
};

// Mutable UI controller. baseline remains unchanged; candidate_value is the
// slider value and the panel rebuilds comparison only when Compare is pressed.
struct TuningPanelController {
  economy::sim::Scenario baseline;
  economy::sim::Knob knob = economy::sim::Knob::weekly_grant;
  std::int64_t candidate_value = 0;
  TuningPanelState state;
  bool initialized = false;
};

[[nodiscard]] std::string format_rate(double value);
[[nodiscard]] std::string format_ratio(double value);
[[nodiscard]] TuningPanelState build_panel_state(
    const economy::sim::TuningComparison& comparison);

#if defined(POKO_STUDIO_WITH_IMGUI)
// Returns true only when the user pressed Compare and a new result was built.
bool draw_tuning_panel(TuningPanelController& controller);
#endif

}  // namespace poko::studio::simulator
