// SIM-08: optional ImGui rendering over the dependency-free tuning model.
#include "tuning_panel.hpp"

#if defined(POKO_STUDIO_WITH_IMGUI)
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace poko::studio::simulator {

namespace {

using economy::sim::Knob;
inline constexpr std::array<Knob, 5> kKnobs{
    Knob::weekly_grant, Knob::payout_per_2min, Knob::tax_percent,
    Knob::anti_farm_strength, Knob::supply_cap};

std::int64_t slider_min(Knob knob) {
  return knob == Knob::supply_cap ? 1 : 0;
}

std::int64_t slider_max(const economy::sim::Scenario& baseline, Knob knob) {
  switch (knob) {
    case Knob::weekly_grant:
      return std::max<std::int64_t>(10'000, baseline.weekly_grant * 4);
    case Knob::payout_per_2min:
      return std::max<std::int64_t>(100, baseline.payout_per_2min * 4);
    case Knob::tax_percent:
    case Knob::anti_farm_strength:
      return 100;
    case Knob::supply_cap:
      return std::max<std::int64_t>(100'000'000, baseline.supply_cap * 2);
  }
  return 100;
}

void reset_candidate(TuningPanelController& controller) {
  controller.candidate_value =
      economy::sim::knob_value(controller.baseline, controller.knob);
  controller.state = {};
}

}  // namespace

bool draw_tuning_panel(TuningPanelController& controller) {
  if (!controller.initialized) {
    reset_candidate(controller);
    controller.initialized = true;
  }

  bool compared = false;
  ImGui::TextUnformatted("Economy tuning");
  ImGui::Separator();

  const char* preview = economy::sim::name(controller.knob).data();
  if (ImGui::BeginCombo("Parameter", preview)) {
    for (const Knob candidate : kKnobs) {
      const bool selected = candidate == controller.knob;
      if (ImGui::Selectable(economy::sim::name(candidate).data(), selected)) {
        controller.knob = candidate;
        reset_candidate(controller);
      }
      if (selected) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }

  const std::int64_t minimum = slider_min(controller.knob);
  const std::int64_t maximum = slider_max(controller.baseline, controller.knob);
  ImGui::SliderScalar("Candidate", ImGuiDataType_S64,
                      &controller.candidate_value, &minimum, &maximum, "%lld");
  ImGui::SameLine();
  if (ImGui::Button("Reset")) reset_candidate(controller);

  if (ImGui::Button("Compare")) {
    const economy::sim::TuningComparison comparison =
        economy::sim::compare_change(controller.baseline, controller.knob,
                                     controller.candidate_value);
    controller.state = build_panel_state(comparison);
    compared = true;
  }

  if (!controller.state.has_result) return compared;

  ImGui::SameLine();
  ImGui::Text("%s", economy::sim::name(controller.state.verdict).data());
  if (ImGui::BeginTable("before-after", 4,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("Metric");
    ImGui::TableSetupColumn("Before");
    ImGui::TableSetupColumn("After");
    ImGui::TableSetupColumn("Status");
    ImGui::TableHeadersRow();
    for (const MetricRow& row : controller.state.rows) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(row.label.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(row.before.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(row.after.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(row.worse ? "worse" : "ok");
    }
    ImGui::EndTable();
  }
  for (const std::string& note : controller.state.notes) {
    ImGui::BulletText("%s", note.c_str());
  }
  ImGui::TextUnformatted(controller.state.stageable
                             ? "Stageable as a new CI golden"
                             : "Blocked: clear regressions before staging");
  return compared;
}

}  // namespace poko::studio::simulator
#endif
