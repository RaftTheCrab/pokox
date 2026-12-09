// MOD-10: per-game moderation trust score (spec 10, "trust score per game").
// A bounded 0..100 score over a game's moderation history that orders the
// Poko Mod queue. It never acts on its own: every punitive action still
// needs two distinct moderator votes (MOD-07), so kModTrustAutoActions is
// false by contract and a test pins it.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace poko::moderation {

inline constexpr int kModTrustMin = 0;
inline constexpr int kModTrustMax = 100;
inline constexpr int kModTrustStart = 60;
inline constexpr bool kModTrustAutoActions = false;

// Reports are normalised per 1,000 player-hours so a popular game is not
// scored down for being popular.
inline constexpr std::int64_t kReportRateScaleHours = 1'000;

struct GameModerationRecord {
  std::int64_t player_hours_30d = 0;
  std::int64_t reports_30d = 0;
  std::int64_t cases_upheld = 0;      // resolved against the game or its players
  std::int64_t cases_dismissed = 0;   // resolved with no action
  std::int64_t detector_hits = 0;     // detector-opened cases
  std::int64_t detector_true = 0;     // of those, upheld
  std::int64_t takedowns = 0;         // game-level takedown actions
  std::int64_t days_published = 0;
};

enum class GameTrustBand : std::uint8_t { critical, watch, normal, trusted };

[[nodiscard]] inline std::string_view name(GameTrustBand band) {
  switch (band) {
    case GameTrustBand::critical: return "critical";
    case GameTrustBand::watch: return "watch";
    case GameTrustBand::normal: return "normal";
    case GameTrustBand::trusted: return "trusted";
  }
  return "unknown";
}

namespace detail {
[[nodiscard]] inline std::int64_t non_negative(std::int64_t value) {
  return value < 0 ? 0 : value;
}
}  // namespace detail

// Reports per 1,000 player-hours, or the raw count when hours are unknown
// (a game that has reports but no recorded play is treated as small).
[[nodiscard]] inline std::int64_t report_rate(const GameModerationRecord& r) {
  const std::int64_t reports = detail::non_negative(r.reports_30d);
  const std::int64_t hours = detail::non_negative(r.player_hours_30d);
  if (hours < kReportRateScaleHours) return reports;
  return reports * kReportRateScaleHours / hours;
}

// Share of detector-opened cases that were upheld, in percent. 100 when no
// detector has fired, so an unexamined game is not penalised.
[[nodiscard]] inline int detector_precision_percent(const GameModerationRecord& r) {
  const std::int64_t hits = detail::non_negative(r.detector_hits);
  if (hits == 0) return 100;
  const std::int64_t good = std::min(hits, detail::non_negative(r.detector_true));
  return static_cast<int>(good * 100 / hits);
}

[[nodiscard]] inline int game_trust_score(const GameModerationRecord& r) {
  std::int64_t score = kModTrustStart;

  // Age and clean history raise it.
  score += std::min<std::int64_t>(15, detail::non_negative(r.days_published) / 30);
  score += std::min<std::int64_t>(10, detail::non_negative(r.cases_dismissed) / 2);

  // Report pressure, upheld cases and takedowns lower it.
  score -= std::min<std::int64_t>(30, report_rate(r) * 3);
  score -= std::min<std::int64_t>(40, 8 * detail::non_negative(r.cases_upheld));
  score -= 25 * detail::non_negative(r.takedowns);

  // Low detector precision is noise, not guilt: it moves the score toward
  // neutral rather than down, so a badly tuned detector cannot sink a game.
  const int precision = detector_precision_percent(r);
  if (precision < 50 && score < kModTrustStart) {
    score += (kModTrustStart - score) / 2;
  }

  score = std::clamp<std::int64_t>(score, kModTrustMin, kModTrustMax);
  return static_cast<int>(score);
}

[[nodiscard]] inline GameTrustBand game_trust_band(const GameModerationRecord& r) {
  const int score = game_trust_score(r);
  if (score < 25) return GameTrustBand::critical;
  if (score < 50) return GameTrustBand::watch;
  if (score < 80) return GameTrustBand::normal;
  return GameTrustBand::trusted;
}

class GameTrustBook {
 public:
  bool set(std::string_view game_id, const GameModerationRecord& record) {
    if (game_id.empty()) return false;
    games_[std::string(game_id)] = record;
    return true;
  }

  [[nodiscard]] const GameModerationRecord* find(std::string_view game_id) const {
    const auto it = games_.find(std::string(game_id));
    return it == games_.end() ? nullptr : &it->second;
  }

  // Unknown games are neutral.
  [[nodiscard]] int score_of(std::string_view game_id) const {
    const GameModerationRecord* record = find(game_id);
    return record == nullptr ? kModTrustStart : game_trust_score(*record);
  }

  // Lowest trust first, ties by game id, so the dashboard order is stable.
  [[nodiscard]] std::vector<std::string> dashboard_order() const {
    std::vector<std::string> order;
    order.reserve(games_.size());
    for (const auto& entry : games_) order.push_back(entry.first);
    std::stable_sort(order.begin(), order.end(),
                     [this](const std::string& a, const std::string& b) {
                       return game_trust_score(games_.at(a)) <
                              game_trust_score(games_.at(b));
                     });
    return order;
  }

  [[nodiscard]] std::size_t size() const { return games_.size(); }

 private:
  std::map<std::string, GameModerationRecord> games_;
};

}  // namespace poko::moderation
