// IDN-07: kill switch (spec 17 SEV0, decision log "Kill switch"). One
// invalidation disables a target for every caller that asks the switch:
// engage(game), engage(market), engage(node) each disable one surface, and
// engage(all_writes) disables all of them at once. The first engage of a
// target is the invalidation and is appended to an immutable event log; a
// repeat engage is idempotent, returns the original event and appends
// nothing, so a retried admin call cannot manufacture a second disable.
// Release is an explicit operator action with its own reason, and releasing
// a target that is not engaged is refused rather than recorded. all_writes
// is a separate flag: releasing it restores the targets that were never
// engaged individually and leaves the ones that were engaged alone.
//
// The switch fails closed. An out-of-range target (a cast from an unknown
// request field) allows nothing, and every refusal carries a reason the
// admin endpoint can return. Time is caller-supplied so tests and Workers
// are deterministic, and an event older than the previous one is refused.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::admin {

enum class Target : std::uint8_t { game, market, node, all_writes };

inline constexpr std::size_t kTargetCount = 4;
inline constexpr std::string_view kAllTargets = "all_writes";

std::string_view name(Target target);

// Maps an endpoint request body value ("game", "market", "node", "all" or
// "all_writes") to a target. Unknown text leaves `out` untouched and returns
// false, so the caller answers invalid_input instead of guessing.
inline bool parse_target(std::string_view text, Target& out) {
  if (text == "game") { out = Target::game; return true; }
  if (text == "market") { out = Target::market; return true; }
  if (text == "node") { out = Target::node; return true; }
  if (text == "all" || text == kAllTargets) { out = Target::all_writes; return true; }
  return false;
}

enum class SwitchError : std::uint8_t {
  none,
  unknown_target,
  empty_operator,
  empty_reason,
  clock_regressed,
  not_engaged,
};

std::string_view name(SwitchError error);
std::string_view operator_explanation(SwitchError error);

struct SwitchEvent {
  std::uint64_t sequence = 0;
  Target target = Target::game;
  bool engaged = false; // true = disabled by this event, false = re-enabled
  std::string actor;
  std::string reason;
  std::int64_t at = 0;
};

struct SwitchResult {
  SwitchError error = SwitchError::none;
  SwitchEvent event;    // the appended event, or the original engage on a repeat
  bool changed = false; // false when the switch was already in that state

  [[nodiscard]] bool ok() const { return error == SwitchError::none; }
};

// Shared by every worker that must honour the switch: hold one instance and
// pass it by reference, as the revocation gate is passed.
class KillSwitch {
public:
  KillSwitch() = default;
  KillSwitch(const KillSwitch&) = delete;
  KillSwitch& operator=(const KillSwitch&) = delete;

  // Disables `target`. The first call is the invalidation; later calls while
  // the target stays engaged return that same event with `changed == false`.
  SwitchResult engage(Target target, std::string_view actor, std::string_view reason,
                      std::int64_t now) {
    std::lock_guard lock(mutex_);
    if (!valid(target)) return {SwitchError::unknown_target, {}, false};
    if (actor.empty()) return {SwitchError::empty_operator, {}, false};
    if (reason.empty()) return {SwitchError::empty_reason, {}, false};
    if (clock_regressed(now)) return {SwitchError::clock_regressed, {}, false};

    const auto index = static_cast<std::size_t>(target);
    if (engaged_[index]) {
      SwitchResult repeat;
      repeat.event = last_event_for(index, true).value_or(SwitchEvent{});
      return repeat;
    }

    engaged_[index] = true;
    return append(target, true, actor, reason, now);
  }

  // Re-enables a target that is engaged. Refused, and nothing is recorded,
  // when the target is already allowing traffic.
  SwitchResult release(Target target, std::string_view actor, std::string_view reason,
                       std::int64_t now) {
    std::lock_guard lock(mutex_);
    if (!valid(target)) return {SwitchError::unknown_target, {}, false};
    if (actor.empty()) return {SwitchError::empty_operator, {}, false};
    if (reason.empty()) return {SwitchError::empty_reason, {}, false};
    if (clock_regressed(now)) return {SwitchError::clock_regressed, {}, false};

    const auto index = static_cast<std::size_t>(target);
    if (!engaged_[index]) return {SwitchError::not_engaged, {}, false};

    engaged_[index] = false;
    return append(target, false, actor, reason, now);
  }

  // True when the target is disabled, directly or through all_writes.
  [[nodiscard]] bool engaged(Target target) const {
    std::lock_guard lock(mutex_);
    if (!valid(target)) return true; // unknown target: fail closed
    const auto index = static_cast<std::size_t>(target);
    return engaged_[index] ||
           (target != Target::all_writes && engaged_[static_cast<std::size_t>(Target::all_writes)]);
  }

  // The check call sites use: false means refuse the work.
  [[nodiscard]] bool allows(Target target) const { return !engaged(target); }

  [[nodiscard]] std::vector<SwitchEvent> events() const {
    std::lock_guard lock(mutex_);
    return events_;
  }

private:
  static bool valid(Target target) {
    return static_cast<std::uint8_t>(target) < kTargetCount;
  }

  bool clock_regressed(std::int64_t now) const {
    return !events_.empty() && now < events_.back().at;
  }

  std::optional<SwitchEvent> last_event_for(std::size_t index, bool engaged) const {
    for (auto it = events_.rbegin(); it != events_.rend(); ++it) {
      if (static_cast<std::size_t>(it->target) == index && it->engaged == engaged) return *it;
    }
    return std::nullopt;
  }

  SwitchResult append(Target target, bool engaged, std::string_view actor,
                      std::string_view reason, std::int64_t now) {
    SwitchEvent event;
    event.sequence = next_sequence_++;
    event.target = target;
    event.engaged = engaged;
    event.actor = std::string(actor);
    event.reason = std::string(reason);
    event.at = now;
    events_.push_back(event);
    SwitchResult result;
    result.event = event;
    result.changed = true;
    return result;
  }

  mutable std::mutex mutex_;
  std::array<bool, kTargetCount> engaged_{};
  std::vector<SwitchEvent> events_;
  std::uint64_t next_sequence_ = 1;
};

inline std::string_view name(Target target) {
  switch (target) {
    case Target::game: return "game";
    case Target::market: return "market";
    case Target::node: return "node";
    case Target::all_writes: return kAllTargets;
  }
  return "unknown";
}

inline std::string_view name(SwitchError error) {
  switch (error) {
    case SwitchError::none: return "none";
    case SwitchError::unknown_target: return "unknown_target";
    case SwitchError::empty_operator: return "empty_operator";
    case SwitchError::empty_reason: return "empty_reason";
    case SwitchError::clock_regressed: return "clock_regressed";
    case SwitchError::not_engaged: return "not_engaged";
  }
  return "unknown";
}

inline std::string_view operator_explanation(SwitchError error) {
  switch (error) {
    case SwitchError::none: return "the switch accepted the change";
    case SwitchError::unknown_target:
      return "the target is not one of game, market, node or all_writes";
    case SwitchError::empty_operator:
      return "an operator identity is required; the switch does not record anonymous changes";
    case SwitchError::empty_reason:
      return "a reason is required; every engage and release is kept as a record";
    case SwitchError::clock_regressed:
      return "the supplied time is older than the last recorded event";
    case SwitchError::not_engaged:
      return "that target is not engaged, so there is nothing to release";
  }
  return "unknown";
}

} // namespace poko::admin
