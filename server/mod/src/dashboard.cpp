// MOD-03: live dashboard cache and five-second freshness.
#include "poko/mod/dashboard.hpp"

#include <utility>

namespace poko::moderation {

std::string_view name(DashboardError error) {
  switch (error) {
    case DashboardError::none:
      return "none";
    case DashboardError::source_failed:
      return "source_failed";
    case DashboardError::stale:
      return "stale";
  }
  return "unknown";
}

std::string_view studio_explanation(DashboardError error) {
  switch (error) {
    case DashboardError::none:
      return {};
    case DashboardError::source_failed:
      return "Firestore could not be read; showing the last snapshot until the next poll.";
    case DashboardError::stale:
      return "The snapshot is older than five seconds; refresh before acting.";
  }
  return {"Unrecognised dashboard error."};
}

DashboardSnapshot LiveDashboard::refresh(std::uint64_t now) {
  std::vector<SessionHeartbeat> sessions;
  ++refresh_count_;
  if (!source_ || !source_(sessions)) {
    DashboardSnapshot failed = cached_;
    failed.error = DashboardError::source_failed;
    return failed;
  }

  DashboardSnapshot fresh;
  fresh.fetched_at = now;
  fresh.sessions = std::move(sessions);
  cached_ = fresh;
  return fresh;
}

DashboardSnapshot LiveDashboard::view(std::uint64_t now) const {
  if (cached_.fresh(now)) return cached_;
  DashboardSnapshot stale;
  stale.error = DashboardError::stale;
  return stale;
}

}  // namespace poko::moderation
