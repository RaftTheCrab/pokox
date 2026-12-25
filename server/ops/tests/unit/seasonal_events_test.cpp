#include "poko/ops/seasonal_events.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "OPS-04 failed: " << message << '\n';
    std::exit(1);
  }
}

constexpr std::uint64_t kDay = 24ull * 60 * 60;

poko::ops::SeasonalEvent make(std::string id, std::uint64_t start, std::uint64_t end,
                              std::int64_t bonus = poko::ops::kBonusScale) {
  poko::ops::SeasonalEvent e;
  e.id = std::move(id);
  e.title = "Event " + e.id;
  e.theme = "winter";
  e.starts_at = start;
  e.ends_at = end;
  e.buns_bonus = bonus;
  return e;
}
}  // namespace

int main() {
  using namespace poko::ops;
  SeasonalCalendar calendar;

  auto bad = make("", 100, 200);
  check(calendar.schedule(bad) == SeasonalError::empty_id, "empty id accepted");
  bad = make("x", 100, 200);
  bad.title.clear();
  check(calendar.schedule(bad) == SeasonalError::empty_title, "empty title accepted");
  check(calendar.schedule(make("x", 200, 200)) == SeasonalError::bad_window,
        "zero-length window accepted");
  check(calendar.schedule(make("x", 300, 200)) == SeasonalError::bad_window,
        "inverted window accepted");
  check(calendar.schedule(make("x", 0, 61 * kDay)) == SeasonalError::too_long,
        "61-day event accepted");
  check(calendar.schedule(make("x", 0, kDay, 999)) == SeasonalError::bad_bonus,
        "sub-1.0x bonus accepted");
  check(calendar.schedule(make("x", 0, kDay, 2'001)) == SeasonalError::bad_bonus,
        "above-2.0x bonus accepted");
  check(calendar.events().empty(), "a refused event was stored");

  // Winter: days 10..20 at 1.5x. Spring: days 30..40 at 1.0x (theme only).
  check(calendar.schedule(make("winter", 10 * kDay, 20 * kDay, 1'500)) == SeasonalError::none,
        "winter refused");
  check(calendar.schedule(make("winter", 50 * kDay, 51 * kDay)) == SeasonalError::duplicate_id,
        "duplicate id accepted");
  check(calendar.schedule(make("clash", 15 * kDay, 25 * kDay)) == SeasonalError::overlap,
        "overlapping event accepted");
  check(calendar.schedule(make("edge", 20 * kDay, 21 * kDay)) == SeasonalError::none,
        "an event starting exactly at the previous end was refused");
  check(calendar.schedule(make("spring", 30 * kDay, 40 * kDay)) == SeasonalError::none,
        "spring refused");
  check(calendar.events().size() == 3, "calendar did not hold three events");

  check(!calendar.active(9 * kDay), "active before the window");
  check(calendar.active(10 * kDay) && calendar.active(10 * kDay)->id == "winter",
        "not active at the inclusive start");
  check(calendar.active(20 * kDay)->id == "edge",
        "exclusive end leaked into the next event");
  check(calendar.buns_bonus_at(15 * kDay) == 1'500, "winter bonus wrong");
  check(calendar.buns_bonus_at(25 * kDay) == kBonusScale, "bonus outside events is not 1.0x");
  check(calendar.buns_bonus_at(35 * kDay) == kBonusScale, "theme-only event changed the bonus");

  check(calendar.upcoming(0)->id == "winter", "upcoming is not the first future event");
  check(calendar.upcoming(12 * kDay)->id == "edge", "upcoming included the running event");
  check(!calendar.upcoming(45 * kDay), "upcoming found an event after the last");

  // Cancelling: only before it starts; a cancelled slot can be reused.
  check(calendar.cancel("nothing", 0) == SeasonalError::unknown_event, "unknown cancel accepted");
  check(calendar.cancel("winter", 10 * kDay) == SeasonalError::already_started,
        "a started event was cancelled");
  check(calendar.cancel("spring", 29 * kDay) == SeasonalError::none, "future cancel refused");
  check(!calendar.active(35 * kDay), "a cancelled event is active");
  check(!calendar.upcoming(25 * kDay), "a cancelled event is upcoming");
  check(calendar.schedule(make("spring2", 32 * kDay, 38 * kDay)) == SeasonalError::none,
        "a cancelled window could not be reused");
  check(calendar.find("spring") != nullptr && calendar.find("spring")->cancelled,
        "the cancelled record disappeared");

  check(!kSeasonalTouchesPokoins, "seasonal events must never touch Pokoins");
  check(name(SeasonalError::overlap) == "overlap", "error names wrong");

  std::cout << "OPS-04 seasonal event calendar passed\n";
}
