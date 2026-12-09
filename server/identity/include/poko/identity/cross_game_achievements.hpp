// COM-08: cross-game achievements (plan 02, "ADD achievements | GAME-04
// covers core; COM-08 cross-game"). GAME-04 counts inside one game; this
// layer counts across games. Progress is fed only by authority-emitted
// events keyed by (game, event id) so a replay counts once and a client
// cannot assert progress. Rewards are badges, never Pokoins.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::identity {

inline constexpr bool kAchievementAwardsPokoins = false;

enum class CrossGameMetric : std::uint8_t {
  games_played,      // distinct games with at least one session
  games_prestiged,   // distinct games with a GAME-04 prestige reset
  lifetime_buns,     // summed across games
};

[[nodiscard]] inline std::string_view name(CrossGameMetric metric) {
  switch (metric) {
    case CrossGameMetric::games_played: return "games_played";
    case CrossGameMetric::games_prestiged: return "games_prestiged";
    case CrossGameMetric::lifetime_buns: return "lifetime_buns";
  }
  return "unknown";
}

struct CrossGameAchievement {
  std::string_view id;
  CrossGameMetric metric;
  std::int64_t threshold;
};

// The v1 set. Ordered by metric then threshold so unlock order is stable.
inline constexpr CrossGameAchievement kCrossGameAchievements[] = {
    {"explorer_5", CrossGameMetric::games_played, 5},
    {"explorer_20", CrossGameMetric::games_played, 20},
    {"prestige_3_games", CrossGameMetric::games_prestiged, 3},
    {"buns_100k_total", CrossGameMetric::lifetime_buns, 100'000},
    {"buns_1m_total", CrossGameMetric::lifetime_buns, 1'000'000},
};

// One authority-emitted event. `event_id` is the authority's id for the
// event inside `game_id`; the pair is the idempotency key.
struct AchievementEvent {
  std::string player;
  std::string game_id;
  std::string event_id;
  CrossGameMetric metric = CrossGameMetric::games_played;
  std::int64_t amount = 1;  // only read for lifetime_buns
  std::uint64_t at = 0;
};

enum class AchievementError : std::uint8_t {
  none,
  empty_player,
  empty_game,
  empty_event,
  negative_amount,
  duplicate_event,
};

[[nodiscard]] inline std::string_view name(AchievementError error) {
  switch (error) {
    case AchievementError::none: return "none";
    case AchievementError::empty_player: return "empty_player";
    case AchievementError::empty_game: return "empty_game";
    case AchievementError::empty_event: return "empty_event";
    case AchievementError::negative_amount: return "negative_amount";
    case AchievementError::duplicate_event: return "duplicate_event";
  }
  return "unknown";
}

struct Unlock {
  std::string achievement_id;
  std::uint64_t at = 0;
};

struct PlayerProgress {
  std::set<std::string> games_played;
  std::set<std::string> games_prestiged;
  std::int64_t lifetime_buns = 0;
  std::vector<Unlock> unlocks;  // append-only, in unlock order

  [[nodiscard]] std::int64_t value(CrossGameMetric metric) const {
    switch (metric) {
      case CrossGameMetric::games_played:
        return static_cast<std::int64_t>(games_played.size());
      case CrossGameMetric::games_prestiged:
        return static_cast<std::int64_t>(games_prestiged.size());
      case CrossGameMetric::lifetime_buns:
        return lifetime_buns;
    }
    return 0;
  }

  [[nodiscard]] bool has(std::string_view achievement_id) const {
    for (const Unlock& unlock : unlocks) {
      if (unlock.achievement_id == achievement_id) return true;
    }
    return false;
  }
};

class CrossGameAchievementLedger {
 public:
  struct Result {
    AchievementError error = AchievementError::none;
    std::vector<std::string> newly_unlocked;
  };

  Result record(const AchievementEvent& event) {
    Result result;
    if (event.player.empty()) { result.error = AchievementError::empty_player; return result; }
    if (event.game_id.empty()) { result.error = AchievementError::empty_game; return result; }
    if (event.event_id.empty()) { result.error = AchievementError::empty_event; return result; }
    if (event.metric == CrossGameMetric::lifetime_buns && event.amount < 0) {
      result.error = AchievementError::negative_amount;
      return result;
    }
    if (!seen_.insert(event.game_id + '\n' + event.event_id).second) {
      result.error = AchievementError::duplicate_event;
      return result;
    }

    PlayerProgress& progress = players_[event.player];
    switch (event.metric) {
      case CrossGameMetric::games_played:
        progress.games_played.insert(event.game_id);
        break;
      case CrossGameMetric::games_prestiged:
        progress.games_played.insert(event.game_id);
        progress.games_prestiged.insert(event.game_id);
        break;
      case CrossGameMetric::lifetime_buns:
        progress.games_played.insert(event.game_id);
        progress.lifetime_buns += event.amount;
        break;
    }

    for (const CrossGameAchievement& achievement : kCrossGameAchievements) {
      if (progress.has(achievement.id)) continue;
      if (progress.value(achievement.metric) < achievement.threshold) continue;
      progress.unlocks.push_back({std::string(achievement.id), event.at});
      result.newly_unlocked.emplace_back(achievement.id);
    }
    return result;
  }

  [[nodiscard]] const PlayerProgress* find(std::string_view player) const {
    const auto it = players_.find(std::string(player));
    return it == players_.end() ? nullptr : &it->second;
  }

  // Badge ids for a profile card (CLI-15): unlock order, never re-sorted.
  [[nodiscard]] std::vector<std::string> badges(std::string_view player) const {
    std::vector<std::string> out;
    const PlayerProgress* progress = find(player);
    if (progress == nullptr) return out;
    for (const Unlock& unlock : progress->unlocks) out.push_back(unlock.achievement_id);
    return out;
  }

  [[nodiscard]] std::size_t players() const { return players_.size(); }

 private:
  std::map<std::string, PlayerProgress> players_;
  std::set<std::string> seen_;
};

}  // namespace poko::identity
