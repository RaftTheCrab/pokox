// MOD-04: moderation drill-down (spec 10). Games are grouped from session
// heartbeats; a slot older than sixty seconds cannot be selected and drops
// out of the games list, while a report's sessionId opens the session
// directly at its characters.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kSlotHeartbeatTimeoutSeconds = 60;

struct SlotRecord {
  std::string game_id;
  std::string session_id;
  std::string source;
  std::string region;
  std::string state;
  std::uint32_t player_count = 0;
  std::string version;
  std::uint64_t heartbeat_at = 0;
};

struct CharacterRecord {
  std::string session_id;
  std::string player_id;
  std::string display_name;
  std::string projected_state;
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  std::string inventory_summary;
  std::uint32_t suspicion = 0;
};

struct ReportRecord {
  std::string report_id;
  std::string session_id;
  std::string player_id;  // empty for a session-level report
  std::string severity;
};

enum class DrillError : std::uint8_t {
  none,
  slot_not_found,
  slot_stale,
};

std::string_view name(DrillError error);
std::string_view studio_explanation(DrillError error);

struct GameRow {
  std::string game_id;
  std::size_t slot_count = 0;
  std::uint64_t player_count = 0;
};

struct DrilldownSource {
  std::vector<SlotRecord> slots;
  std::vector<CharacterRecord> characters;
  std::vector<ReportRecord> reports;
};

// Returns false when Firestore could not be read; the previous snapshot stays.
using DrilldownLoader = std::function<bool(DrilldownSource&)>;

struct SlotSelection {
  DrillError error = DrillError::none;
  SlotRecord slot;
  std::vector<CharacterRecord> characters;
  std::vector<ReportRecord> reports;

  [[nodiscard]] bool ok() const { return error == DrillError::none; }
};

class DrilldownModel {
 public:
  explicit DrilldownModel(DrilldownLoader loader)
      : loader_(std::move(loader)) {}

  // One Firestore read; a failed read keeps the previous snapshot.
  bool refresh();

  // Step 1: games online with player counts summed over fresh slots.
  [[nodiscard]] std::vector<GameRow> games(std::uint64_t now) const;

  // Step 2: fresh slots of one game.
  [[nodiscard]] std::vector<SlotRecord> slots(std::string_view game_id,
                                              std::uint64_t now) const;

  // Steps 3 to 5: the selected slot with its characters and attached reports.
  // A slot whose heartbeat is older than sixty seconds is not selectable.
  [[nodiscard]] SlotSelection select(std::string_view game_id,
                                     std::string_view session_id,
                                     std::uint64_t now) const;

  // Direct entry from a report: jumps to the session's characters.
  [[nodiscard]] SlotSelection open_session(std::string_view session_id,
                                           std::uint64_t now) const;

  [[nodiscard]] const DrilldownSource& snapshot() const { return source_; }

 private:
  DrilldownLoader loader_;
  DrilldownSource source_;
};

}  // namespace poko::moderation
