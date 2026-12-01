#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace poko::studio {

// LOC-11: optional audio cues for focus, success, error and warning. A cue is
// a semantic event, not a sound: the router decides whether the moment earns a
// sound and the shell maps the cue to its own audio bank, so every app can turn
// cues off without touching the UI runtime. The event names are the
// case-sensitive strings "focus", "success", "error" and "warning"; any other
// string, including a differently-cased name, has no cue.
//
// A router is enabled by default and holds one entry per cue: a minimum
// interval (default 50 ms), a gain in 0..100 (default 100) and a mute flag
// (default off). `emit` answers whether the cue should play now: it is true
// when the router is enabled, the cue is not muted, and either the cue has
// never emitted or at least that cue's interval has elapsed since its last
// emission. An interval of zero lets a cue repeat at the same timestamp. Each
// cue tracks its own last emission, so one cue's interval never delays another.
// A suppressed call (disabled, muted or inside the interval) records nothing,
// so enabling or unmuting does not inherit a phantom interval.
//
// `now_ms` is a caller-supplied monotonic millisecond clock. A value at or
// above the cue's last value measures elapsed time normally; a smaller value
// means the clock restarted and counts as a fresh interval, so the call emits
// and the cue rebases on that value. Elapsed time uses saturating subtraction: a
// clock that wraps past `UINT64_MAX` to 0 is a backwards clock, never a
// near-zero interval.
//
// Gain is clamped to 0..100 on write. Gain 0 is silent but still routed;
// muting is the per-cue disable switch. Mute, gain, interval and the enabled
// flag are configuration and survive `reset_intervals`, which clears only the
// recorded emission times. Every entry is a value; the router allocates nothing
// and the event mapping returns string views.

enum class Cue : std::uint8_t { Focus, Success, Error, Warning };

inline constexpr std::size_t kCueCount = 4;

static_assert(static_cast<std::size_t>(Cue::Warning) + 1 == kCueCount);

[[nodiscard]] std::string_view cue_event(Cue cue);
[[nodiscard]] std::optional<Cue> cue_from_event(std::string_view event);

class CueRouter {
 public:
  static constexpr std::uint32_t kDefaultMinIntervalMs = 50;
  static constexpr std::uint8_t kMaxGain = 100;

  CueRouter() = default;

  [[nodiscard]] bool enabled() const;
  void set_enabled(bool enabled);

  [[nodiscard]] std::uint32_t min_interval_ms(Cue cue) const;
  void set_min_interval_ms(Cue cue, std::uint32_t interval_ms);

  [[nodiscard]] int gain(Cue cue) const;
  void set_gain(Cue cue, int gain);

  [[nodiscard]] bool muted(Cue cue) const;
  void set_muted(Cue cue, bool muted);

  [[nodiscard]] bool emit(Cue cue, std::uint64_t now_ms);
  void reset_intervals();

 private:
  struct Entry {
    std::uint64_t last_ms = 0;
    std::uint32_t interval_ms = kDefaultMinIntervalMs;
    std::uint8_t gain = kMaxGain;
    bool has_last = false;
    bool muted = false;
  };

  static constexpr std::size_t index_of(Cue cue) { return static_cast<std::size_t>(cue); }

  std::array<Entry, kCueCount> cues_{};
  bool enabled_ = true;
};

}  // namespace poko::studio
