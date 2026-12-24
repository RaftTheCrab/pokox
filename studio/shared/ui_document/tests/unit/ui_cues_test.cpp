// LOC-11: optional audio cues. Asserts that the four event names are
// case-sensitive and round-trip, that unknown names have no cue, that a fresh
// router is enabled with a 50 ms interval, full gain and no mute, that a cue
// repeats only when its own interval has elapsed and again exactly at the
// boundary, that cues never delay each other, that a backwards clock starts a
// fresh interval, that a clock at the uint64 ceiling and a wrap to zero saturate
// instead of wrapping, that per-cue mute silences only its cue, survives an
// interval reset and leaves no phantom interval, that gain clamps to 0..100,
// that a disabled router records nothing, and that a reset clears only emission
// times.
#include "poko/studio/ui_cues.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>

namespace {

int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using namespace poko::studio;

constexpr std::array<Cue, kCueCount> kAllCues{Cue::Focus, Cue::Success, Cue::Error,
                                              Cue::Warning};
static_assert(kAllCues.size() == kCueCount);

void test_event_names() {
  CHECK(cue_event(Cue::Focus) == "focus");
  CHECK(cue_event(Cue::Success) == "success");
  CHECK(cue_event(Cue::Error) == "error");
  CHECK(cue_event(Cue::Warning) == "warning");

  CHECK(cue_from_event("focus") == Cue::Focus);
  CHECK(cue_from_event("success") == Cue::Success);
  CHECK(cue_from_event("error") == Cue::Error);
  CHECK(cue_from_event("warning") == Cue::Warning);

  CHECK(cue_from_event("") == std::nullopt);
  CHECK(cue_from_event("Focus") == std::nullopt);
  CHECK(cue_from_event("FOCUS") == std::nullopt);
  CHECK(cue_from_event("focus ") == std::nullopt);
  CHECK(cue_from_event(" focus") == std::nullopt);
  CHECK(cue_from_event("focused") == std::nullopt);
  CHECK(cue_from_event("warn") == std::nullopt);
  CHECK(cue_from_event("successes") == std::nullopt);

  for (Cue cue : kAllCues) {
    const std::optional<Cue> parsed = cue_from_event(cue_event(cue));
    CHECK(parsed.has_value());
    CHECK(parsed.has_value() && *parsed == cue);
  }
}

void test_defaults() {
  CueRouter router;
  CHECK(router.enabled());
  static_assert(CueRouter::kDefaultMinIntervalMs == 50);
  static_assert(CueRouter::kMaxGain == 100);

  for (Cue cue : kAllCues) {
    CHECK(router.min_interval_ms(cue) == CueRouter::kDefaultMinIntervalMs);
    CHECK(router.gain(cue) == CueRouter::kMaxGain);
    CHECK(!router.muted(cue));
    CHECK(router.emit(cue, 0));
  }
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 0));
}

void test_interval_boundary() {
  CueRouter router;
  CHECK(router.emit(Cue::Focus, 1000));
  CHECK(!router.emit(Cue::Focus, 1029));
  CHECK(!router.emit(Cue::Focus, 1049));
  CHECK(router.emit(Cue::Focus, 1050));
  CHECK(!router.emit(Cue::Focus, 1099));
  CHECK(router.emit(Cue::Focus, 1100));

  router.set_min_interval_ms(Cue::Error, 200);
  CHECK(router.emit(Cue::Error, 0));
  CHECK(!router.emit(Cue::Error, 199));
  CHECK(router.emit(Cue::Error, 200));
  CHECK(!router.emit(Cue::Error, 399));
  CHECK(router.emit(Cue::Error, 400));

  router.set_min_interval_ms(Cue::Warning, 0);
  CHECK(router.emit(Cue::Warning, 7));
  CHECK(router.emit(Cue::Warning, 7));
  CHECK(router.emit(Cue::Warning, 7));
}

void test_independent_cues() {
  CueRouter router;
  for (Cue cue : kAllCues) CHECK(router.emit(cue, 1000));
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 1049));
  for (Cue cue : kAllCues) CHECK(router.emit(cue, 1050));
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 1050));

  router.set_min_interval_ms(Cue::Warning, 0);
  CHECK(router.emit(Cue::Warning, 1050));
  CHECK(!router.emit(Cue::Focus, 1050));
  CHECK(!router.emit(Cue::Success, 1099));
  CHECK(router.emit(Cue::Success, 1100));

  router.set_min_interval_ms(Cue::Focus, 500);
  CHECK(!router.emit(Cue::Focus, 1400));
  CHECK(router.emit(Cue::Focus, 1550));
}

void test_backward_clock() {
  CueRouter router;
  CHECK(router.emit(Cue::Focus, 5000));
  CHECK(router.emit(Cue::Focus, 4000));
  CHECK(!router.emit(Cue::Focus, 4020));
  CHECK(!router.emit(Cue::Focus, 4049));
  CHECK(router.emit(Cue::Focus, 4050));
  CHECK(!router.emit(Cue::Focus, 4051));
  CHECK(router.emit(Cue::Focus, 4100));
}

void test_overflow() {
  constexpr std::uint64_t max_ms = std::numeric_limits<std::uint64_t>::max();
  CueRouter router;
  CHECK(router.emit(Cue::Focus, max_ms - 100));
  CHECK(!router.emit(Cue::Focus, max_ms - 51));
  CHECK(router.emit(Cue::Focus, max_ms - 50));
  CHECK(!router.emit(Cue::Focus, max_ms - 1));
  CHECK(router.emit(Cue::Focus, max_ms));
  CHECK(router.emit(Cue::Focus, 0));
  CHECK(!router.emit(Cue::Focus, 1));
  CHECK(!router.emit(Cue::Focus, 49));
  CHECK(router.emit(Cue::Focus, 50));

  CueRouter wrapped;
  CHECK(wrapped.emit(Cue::Warning, max_ms));
  CHECK(wrapped.emit(Cue::Warning, max_ms - 1));
  CHECK(!wrapped.emit(Cue::Warning, max_ms - 1));
  CHECK(!wrapped.emit(Cue::Warning, max_ms));
}

void test_mute() {
  CueRouter router;
  router.set_muted(Cue::Focus, true);
  CHECK(router.muted(Cue::Focus));
  CHECK(!router.emit(Cue::Focus, 0));
  CHECK(!router.emit(Cue::Focus, 1000));
  CHECK(!router.emit(Cue::Focus, 1010));
  CHECK(!router.muted(Cue::Success));
  CHECK(router.emit(Cue::Success, 0));
  CHECK(!router.emit(Cue::Success, 10));

  router.set_muted(Cue::Focus, false);
  CHECK(!router.muted(Cue::Focus));
  CHECK(router.emit(Cue::Focus, 2000));
  CHECK(!router.emit(Cue::Focus, 2049));
  CHECK(router.emit(Cue::Focus, 2050));

  router.set_min_interval_ms(Cue::Success, 1000);
  router.set_muted(Cue::Success, true);
  CHECK(!router.emit(Cue::Success, 1500));
  router.set_muted(Cue::Success, false);
  CHECK(router.emit(Cue::Success, 1500));

  router.set_muted(Cue::Warning, true);
  router.reset_intervals();
  CHECK(router.muted(Cue::Warning));
  CHECK(!router.emit(Cue::Warning, 9000));
}

void test_gain() {
  CueRouter router;
  CHECK(router.gain(Cue::Focus) == 100);
  router.set_gain(Cue::Focus, 150);
  CHECK(router.gain(Cue::Focus) == CueRouter::kMaxGain);
  router.set_gain(Cue::Focus, 101);
  CHECK(router.gain(Cue::Focus) == 100);
  router.set_gain(Cue::Focus, -1);
  CHECK(router.gain(Cue::Focus) == 0);
  router.set_gain(Cue::Focus, 0);
  CHECK(router.gain(Cue::Focus) == 0);
  router.set_gain(Cue::Focus, 100);
  CHECK(router.gain(Cue::Focus) == 100);
  router.set_gain(Cue::Focus, 42);
  CHECK(router.gain(Cue::Focus) == 42);

  router.set_gain(Cue::Success, 0);
  CHECK(router.gain(Cue::Success) == 0);
  CHECK(!router.muted(Cue::Success));
  CHECK(router.emit(Cue::Success, 100));
  CHECK(router.gain(Cue::Error) == 100);
  CHECK(router.gain(Cue::Warning) == 100);

  router.reset_intervals();
  CHECK(router.gain(Cue::Focus) == 42);
  CHECK(router.gain(Cue::Success) == 0);
}

void test_disabled() {
  CueRouter router;
  router.set_enabled(false);
  CHECK(!router.enabled());
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 500));

  router.set_enabled(true);
  CHECK(router.enabled());
  for (Cue cue : kAllCues) CHECK(router.emit(cue, 500));
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 510));

  router.set_enabled(false);
  CHECK(!router.emit(Cue::Focus, 520));
  router.set_enabled(true);
  CHECK(router.emit(Cue::Focus, 550));
}

void test_reset_intervals() {
  CueRouter router;
  for (Cue cue : kAllCues) CHECK(router.emit(cue, 1000));
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 1010));

  router.reset_intervals();
  for (Cue cue : kAllCues) CHECK(router.emit(cue, 1010));
  for (Cue cue : kAllCues) CHECK(!router.emit(cue, 1011));

  router.set_min_interval_ms(Cue::Warning, 300);
  router.set_gain(Cue::Warning, 25);
  router.set_muted(Cue::Error, true);
  router.reset_intervals();
  CHECK(router.min_interval_ms(Cue::Warning) == 300);
  CHECK(router.gain(Cue::Warning) == 25);
  CHECK(router.muted(Cue::Error));
  CHECK(!router.emit(Cue::Error, 2000));

  router.reset_intervals();
  CHECK(router.min_interval_ms(Cue::Warning) == 300);
  CHECK(router.gain(Cue::Warning) == 25);
  CHECK(router.muted(Cue::Error));
  CHECK(!router.emit(Cue::Error, 2000));
}

}  // namespace

int main() {
  test_event_names();
  test_defaults();
  test_interval_boundary();
  test_independent_cues();
  test_backward_clock();
  test_overflow();
  test_mute();
  test_gain();
  test_disabled();
  test_reset_intervals();
  if (failures != 0) {
    std::fprintf(stderr, "ui_cues_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_cues_test: all checks passed\n");
  return 0;
}
