// MOD-04: drill-down grouping, sixty-second slot timeout and direct session
// entry.
#include "poko/mod/drilldown.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <utility>

namespace poko::moderation {

namespace {

bool slot_fresh(const SlotRecord& slot, std::uint64_t now) {
  return slot.heartbeat_at != 0 && now >= slot.heartbeat_at &&
         now - slot.heartbeat_at <= kSlotHeartbeatTimeoutSeconds;
}

const SlotRecord* find_slot(const DrilldownSource& source,
                            std::string_view game_id,
                            std::string_view session_id) {
  for (const auto& slot : source.slots) {
    if (slot.session_id != session_id) continue;
    if (!game_id.empty() && slot.game_id != game_id) continue;
    return &slot;
  }
  return nullptr;
}

SlotSelection selection_for(const DrilldownSource& source,
                            const SlotRecord& slot) {
  SlotSelection selection;
  selection.slot = slot;
  for (const auto& character : source.characters) {
    if (character.session_id == slot.session_id) {
      selection.characters.push_back(character);
    }
  }
  for (const auto& report : source.reports) {
    if (report.session_id == slot.session_id) {
      selection.reports.push_back(report);
    }
  }
  std::sort(selection.characters.begin(), selection.characters.end(),
            [](const CharacterRecord& lhs, const CharacterRecord& rhs) {
              return lhs.player_id < rhs.player_id;
            });
  std::sort(selection.reports.begin(), selection.reports.end(),
            [](const ReportRecord& lhs, const ReportRecord& rhs) {
              return lhs.report_id < rhs.report_id;
            });
  return selection;
}

}  // namespace

std::string_view name(DrillError error) {
  static constexpr std::array<std::string_view, 3> kNames{
      "none", "slot_not_found", "slot_stale"};
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(DrillError error) {
  switch (error) {
    case DrillError::none:
      return {};
    case DrillError::slot_not_found:
      return "The session is not in the live snapshot; refresh the dashboard.";
    case DrillError::slot_stale:
      return "The slot heartbeat is older than sixty seconds; it cannot be selected.";
  }
  return {"Unrecognised drill-down error."};
}

bool DrilldownModel::refresh() {
  DrilldownSource next;
  if (!loader_ || !loader_(next)) return false;
  source_ = std::move(next);
  return true;
}

std::vector<GameRow> DrilldownModel::games(std::uint64_t now) const {
  std::map<std::string, GameRow> grouped;
  for (const auto& slot : source_.slots) {
    if (!slot_fresh(slot, now)) continue;
    GameRow& row = grouped[slot.game_id];
    row.game_id = slot.game_id;
    ++row.slot_count;
    row.player_count += slot.player_count;
  }
  std::vector<GameRow> rows;
  rows.reserve(grouped.size());
  for (auto& [id, row] : grouped) rows.push_back(std::move(row));
  return rows;
}

std::vector<SlotRecord> DrilldownModel::slots(std::string_view game_id,
                                              std::uint64_t now) const {
  std::vector<SlotRecord> fresh;
  for (const auto& slot : source_.slots) {
    if (slot.game_id == game_id && slot_fresh(slot, now)) {
      fresh.push_back(slot);
    }
  }
  std::sort(fresh.begin(), fresh.end(),
            [](const SlotRecord& lhs, const SlotRecord& rhs) {
              return lhs.session_id < rhs.session_id;
            });
  return fresh;
}

SlotSelection DrilldownModel::select(std::string_view game_id,
                                     std::string_view session_id,
                                     std::uint64_t now) const {
  if (const SlotRecord* slot = find_slot(source_, game_id, session_id)) {
    if (!slot_fresh(*slot, now)) {
      SlotSelection stale;
      stale.error = DrillError::slot_stale;
      return stale;
    }
    return selection_for(source_, *slot);
  }
  SlotSelection missing;
  missing.error = DrillError::slot_not_found;
  return missing;
}

SlotSelection DrilldownModel::open_session(std::string_view session_id,
                                           std::uint64_t now) const {
  return select({}, session_id, now);
}

}  // namespace poko::moderation
