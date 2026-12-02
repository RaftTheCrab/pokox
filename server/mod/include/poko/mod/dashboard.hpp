// MOD-03: live moderation dashboard (spec 10). The Firestore transport is
// injected as a source callback, so the freshness policy is testable without
// network or credentials: a snapshot older than five seconds is stale and the
// dashboard asks the source again instead of showing outdated games.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kDashboardFreshnessSeconds = 5;

struct SessionHeartbeat {
  std::string game_id;
  std::string session_id;
  std::string host_player_id;
  std::string region;
  std::uint32_t player_count = 0;
  bool flagged = false;
  std::uint64_t heartbeat_at = 0;
};

enum class DashboardError : std::uint8_t {
  none,
  source_failed,
  stale,
};

std::string_view name(DashboardError error);
std::string_view studio_explanation(DashboardError error);

// Returns false when Firestore could not be read; the previous snapshot then
// stays in place for the next refresh attempt.
using DashboardSource = std::function<bool(std::vector<SessionHeartbeat>&)>;

struct DashboardSnapshot {
  DashboardError error = DashboardError::none;
  std::uint64_t fetched_at = 0;
  std::vector<SessionHeartbeat> sessions;

  [[nodiscard]] bool ok() const { return error == DashboardError::none; }
  [[nodiscard]] bool fresh(std::uint64_t now) const {
    return fetched_at != 0 && now >= fetched_at &&
           now - fetched_at <= kDashboardFreshnessSeconds;
  }
};

class LiveDashboard {
 public:
  explicit LiveDashboard(DashboardSource source) : source_(std::move(source)) {}

  // Pulls Firestore once. On failure the cached snapshot is kept.
  DashboardSnapshot refresh(std::uint64_t now);

  // Cached view: the last good snapshot while it is at most five seconds old,
  // otherwise `stale` with no games.
  [[nodiscard]] DashboardSnapshot view(std::uint64_t now) const;

  [[nodiscard]] const DashboardSnapshot& cached() const { return cached_; }
  [[nodiscard]] std::size_t refresh_count() const { return refresh_count_; }

 private:
  DashboardSource source_;
  DashboardSnapshot cached_;
  std::size_t refresh_count_ = 0;
};

}  // namespace poko::moderation
