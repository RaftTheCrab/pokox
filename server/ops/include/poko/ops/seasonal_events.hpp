// OPS-04: seasonal events (plan 02, "ADD seasonal events"). A calendar of
// non-overlapping platform events with a buns bonus and a theme tag. Events
// never touch Pokoins: the weekly grant and payouts are R-driven (spec 09)
// and a seasonal multiplier on hard currency would silently mint supply.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::ops {

inline constexpr std::uint64_t kSeasonalMaxDurationSeconds = 60ull * 24 * 60 * 60;
inline constexpr std::int64_t kBonusScale = 1'000;        // permille, 1000 == 1.0x
inline constexpr std::int64_t kSeasonalMaxBonus = 2'000;  // 2.0x on buns
inline constexpr bool kSeasonalTouchesPokoins = false;

struct SeasonalEvent {
  std::string id;
  std::string title;
  std::string theme;              // cosmetic tag the client may style on
  std::uint64_t starts_at = 0;    // inclusive, unix seconds
  std::uint64_t ends_at = 0;      // exclusive
  std::int64_t buns_bonus = kBonusScale;
  bool cancelled = false;

  [[nodiscard]] bool active_at(std::uint64_t now) const {
    return !cancelled && now >= starts_at && now < ends_at;
  }
};

enum class SeasonalError : std::uint8_t {
  none,
  empty_id,
  empty_title,
  bad_window,
  too_long,
  bad_bonus,
  duplicate_id,
  overlap,
  unknown_event,
  already_started,
};

[[nodiscard]] inline std::string_view name(SeasonalError error) {
  switch (error) {
    case SeasonalError::none: return "none";
    case SeasonalError::empty_id: return "empty_id";
    case SeasonalError::empty_title: return "empty_title";
    case SeasonalError::bad_window: return "bad_window";
    case SeasonalError::too_long: return "too_long";
    case SeasonalError::bad_bonus: return "bad_bonus";
    case SeasonalError::duplicate_id: return "duplicate_id";
    case SeasonalError::overlap: return "overlap";
    case SeasonalError::unknown_event: return "unknown_event";
    case SeasonalError::already_started: return "already_started";
  }
  return "unknown";
}

class SeasonalCalendar {
 public:
  // Validates and inserts. Refusals write nothing.
  SeasonalError schedule(const SeasonalEvent& event) {
    if (event.id.empty()) return SeasonalError::empty_id;
    if (event.title.empty()) return SeasonalError::empty_title;
    if (event.ends_at <= event.starts_at) return SeasonalError::bad_window;
    if (event.ends_at - event.starts_at > kSeasonalMaxDurationSeconds) {
      return SeasonalError::too_long;
    }
    if (event.buns_bonus < kBonusScale || event.buns_bonus > kSeasonalMaxBonus) {
      return SeasonalError::bad_bonus;
    }
    if (find(event.id) != nullptr) return SeasonalError::duplicate_id;
    for (const SeasonalEvent& other : events_) {
      if (other.cancelled) continue;
      if (event.starts_at < other.ends_at && other.starts_at < event.ends_at) {
        return SeasonalError::overlap;
      }
    }
    SeasonalEvent stored = event;
    stored.cancelled = false;
    events_.push_back(std::move(stored));
    std::stable_sort(events_.begin(), events_.end(),
                     [](const SeasonalEvent& a, const SeasonalEvent& b) {
                       return a.starts_at < b.starts_at;
                     });
    return SeasonalError::none;
  }

  // Only a future event can be cancelled: once it has started, players have
  // seen its terms and the record stays as announced.
  SeasonalError cancel(std::string_view id, std::uint64_t now) {
    SeasonalEvent* event = find_mut(id);
    if (event == nullptr) return SeasonalError::unknown_event;
    if (now >= event->starts_at) return SeasonalError::already_started;
    event->cancelled = true;
    return SeasonalError::none;
  }

  [[nodiscard]] const SeasonalEvent* find(std::string_view id) const {
    for (const SeasonalEvent& event : events_) {
      if (event.id == id) return &event;
    }
    return nullptr;
  }

  // At most one event is active because windows cannot overlap.
  [[nodiscard]] std::optional<SeasonalEvent> active(std::uint64_t now) const {
    for (const SeasonalEvent& event : events_) {
      if (event.active_at(now)) return event;
    }
    return std::nullopt;
  }

  // The buns multiplier in force now: 1.0x outside any event.
  [[nodiscard]] std::int64_t buns_bonus_at(std::uint64_t now) const {
    const auto event = active(now);
    return event ? event->buns_bonus : kBonusScale;
  }

  // Next event that has not started, for the client's "coming soon" strip.
  [[nodiscard]] std::optional<SeasonalEvent> upcoming(std::uint64_t now) const {
    for (const SeasonalEvent& event : events_) {
      if (!event.cancelled && event.starts_at > now) return event;
    }
    return std::nullopt;
  }

  [[nodiscard]] const std::vector<SeasonalEvent>& events() const { return events_; }

 private:
  SeasonalEvent* find_mut(std::string_view id) {
    for (SeasonalEvent& event : events_) {
      if (event.id == id) return &event;
    }
    return nullptr;
  }

  std::vector<SeasonalEvent> events_;  // sorted by starts_at
};

}  // namespace poko::ops
