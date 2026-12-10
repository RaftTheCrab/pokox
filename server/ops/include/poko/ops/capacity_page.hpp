// OPS-08: Hugging Face capacity page (plan 02, "ENH HF capacity page").
//
// Plan 03: "Three client applications connect through Cloudflare Workers to
// the platform backend/authority on the single grandfathered Hugging Face
// Space... the Space never hosts a session", and "Hugging Face CPU Basic
// (1 grandfathered Space) | Platform backend/authority only — accounts,
// Pokoins, ledger, moderation, publishing | 48h inactivity shutdown
// (mitigated by wake lock + cron); 50 GB non-persistent disk".
//
// Spec 07: "Platform CCU (Edgegap) | D1 | Atomic, hard cap 20; global
// uncapped", "Per-game platform slots | D1 | Max 3", "When platform CCU is
// 20, allocation returns only donated/BYO slots or a queue", and "Every
// wake logs duration and outcome in D1. If median wake exceeds the 60 s
// boot budget over a week, that is evidence to revisit the no-card
// constraint later".
//
// This module is a read-only projection, never a second source of truth.
// It reads the BAK-11 registry and the BAK-12 wake log and answers the
// three questions the page exists to answer: is there platform capacity
// left, are wakes inside the boot budget, and is the Space about to be
// shut down for inactivity. Nothing here admits a player, frees a seat or
// mutates a slot; every counter it reports comes from the registry's own
// atomic counter so the page can never disagree with admission.
//
// The page is public, so `redact()` drops every identifier: slot ids,
// regions and game ids would let a reader enumerate donor hardware or map
// a developer's realm topology. The public projection is aggregates only.
#pragma once

#include "poko/matchmaker/slot_registry.hpp"
#include "poko/matchmaker/wake_lock.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace poko::ops {

// 48 h inactivity shutdown (plan 03). Ticks are unix seconds, the same
// unit the registry and wake log use.
inline constexpr std::uint64_t kSpaceInactivitySeconds = 48ull * 60 * 60;

// "Mitigated by wake lock + cron": the cron ping must land comfortably
// inside the window. Anything under this remaining is worth flagging.
inline constexpr std::uint64_t kSpaceInactivityWarnSeconds = 6ull * 60 * 60;

// Spec 07 cold start: the boot budget the median wake is measured against.
// Note this is the *budget*, not WakeLock::kWakeTimeoutTicks, which is the
// lock TTL. A wake can complete inside the TTL and still miss the budget.
inline constexpr std::uint64_t kWakeBootBudgetSeconds = 60;

// Amber once this many of the 20 platform seats are taken.
inline constexpr std::uint32_t kPlatformCcuWarnSeats = 16;

// The page never writes. Pinned so a future contributor who adds a
// mutating method has to change a documented constant first.
inline constexpr bool kCapacityPageMutatesState = false;

enum class CapacityHealth : std::uint8_t { green, amber, red };

[[nodiscard]] inline std::string_view name(CapacityHealth health) {
  switch (health) {
    case CapacityHealth::green: return "green";
    case CapacityHealth::amber: return "amber";
    case CapacityHealth::red: return "red";
  }
  return "unknown";
}

// Slot-state counts for one source. Platform, donated and BYO are kept
// apart because only platform seats count against the cap of 20; mixing
// them would make the page claim the platform is full when donated
// capacity is idle, which is exactly the misreading spec 07 warns about
// ("20 CCU is the platform-slot cap only... Donated nodes add capacity on
// top; global CCU is uncapped").
struct SlotStateCounts {
  std::uint32_t cold = 0;
  std::uint32_t waking = 0;
  std::uint32_t ready = 0;
  std::uint32_t full = 0;
  std::uint32_t draining = 0;
  std::uint32_t dead = 0;
  std::uint32_t seats_used = 0;

  [[nodiscard]] std::uint32_t total() const {
    return cold + waking + ready + full + draining + dead;
  }
  // Slots a player could actually be placed on right now.
  [[nodiscard]] std::uint32_t serving() const { return ready + full; }
};

struct WakeStats {
  std::uint32_t attempts = 0;      // every logged wake, any outcome
  std::uint32_t ready = 0;         // reached Ready
  std::uint32_t timeouts = 0;      // first strike
  std::uint32_t failed_twice = 0;  // two strikes, slot went Dead
  std::uint64_t median_seconds = 0;  // of successful wakes only
  std::uint64_t slowest_seconds = 0;
  std::uint32_t over_budget = 0;   // successful wakes past the 60 s budget

  // Spec 07's weekly evidence test. False when no wake has succeeded: an
  // empty sample is not evidence of a breach.
  [[nodiscard]] bool median_over_budget() const {
    return ready > 0 && median_seconds > kWakeBootBudgetSeconds;
  }
};

// Per-game platform slot usage against the max of 3. Dropped from the
// public projection.
struct GameSlotUsage {
  std::string game_id;
  std::uint32_t platform_slots = 0;
  std::uint32_t seats_used = 0;

  [[nodiscard]] bool at_slot_cap() const {
    return platform_slots >= poko::matchmaker::SlotRegistry::kPlatformSlotsPerGame;
  }
};

struct CapacitySnapshot {
  std::uint64_t generated_at = 0;

  // Platform CCU, straight from the registry's atomic counter.
  std::uint32_t platform_ccu_used = 0;
  std::uint32_t platform_ccu_cap = poko::matchmaker::SlotRegistry::kPlatformCcuCap;

  SlotStateCounts platform;
  SlotStateCounts donated;
  SlotStateCounts byo;

  std::vector<GameSlotUsage> games;  // sorted by game_id, empty when redacted
  WakeStats wakes;

  // 48 h inactivity shutdown.
  std::uint64_t last_activity_at = 0;
  std::uint64_t seconds_until_shutdown = 0;
  bool space_asleep = false;

  bool redacted = false;

  [[nodiscard]] std::uint32_t platform_seats_free() const {
    return platform_ccu_used >= platform_ccu_cap
               ? 0u
               : platform_ccu_cap - platform_ccu_used;
  }

  // Spec 07: "When platform CCU is 20, allocation returns only donated/BYO
  // slots or a queue." This is the page's headline fact.
  [[nodiscard]] bool platform_full() const { return platform_seats_free() == 0; }

  // Capacity that is not subject to the cap of 20.
  [[nodiscard]] std::uint32_t community_seats_used() const {
    return donated.seats_used + byo.seats_used;
  }

  // Total live players the platform knows about, capped and uncapped.
  [[nodiscard]] std::uint32_t total_seats_used() const {
    return platform_ccu_used + community_seats_used();
  }

  // Can a session be placed at all right now, from any source?
  [[nodiscard]] bool any_capacity() const {
    if (space_asleep) return false;
    if (!platform_full() && platform.ready > 0) return true;
    return donated.ready > 0 || byo.ready > 0;
  }

  [[nodiscard]] CapacityHealth health() const {
    // Red: nowhere to place a session, the authority is down, or the cold
    // start is measurably outside its budget.
    if (space_asleep) return CapacityHealth::red;
    if (!any_capacity()) return CapacityHealth::red;
    if (wakes.median_over_budget()) return CapacityHealth::red;
    // Amber: running out of headroom, losing slots, or the keep-alive is
    // late enough that the 48 h shutdown is in sight.
    if (platform_ccu_used >= kPlatformCcuWarnSeats) return CapacityHealth::amber;
    if (platform.dead + donated.dead + byo.dead > 0) return CapacityHealth::amber;
    if (seconds_until_shutdown <= kSpaceInactivityWarnSeconds) return CapacityHealth::amber;
    if (wakes.failed_twice > 0) return CapacityHealth::amber;
    return CapacityHealth::green;
  }

  // The reasons behind the band, in a fixed order so the page text is
  // deterministic and testable.
  [[nodiscard]] std::vector<std::string> notes() const {
    std::vector<std::string> out;
    if (space_asleep) out.emplace_back("space_asleep");
    if (platform_full()) out.emplace_back("platform_ccu_full");
    if (!any_capacity()) out.emplace_back("no_ready_slots");
    if (wakes.median_over_budget()) out.emplace_back("median_wake_over_budget");
    if (!space_asleep && platform_ccu_used >= kPlatformCcuWarnSeats) {
      out.emplace_back("platform_ccu_low_headroom");
    }
    if (platform.dead + donated.dead + byo.dead > 0) out.emplace_back("dead_slots");
    if (wakes.failed_twice > 0) out.emplace_back("wake_failed_twice");
    if (!space_asleep && seconds_until_shutdown <= kSpaceInactivityWarnSeconds) {
      out.emplace_back("inactivity_shutdown_near");
    }
    return out;
  }

  // The public projection: aggregates only. Slot ids, regions and game ids
  // are identifiers of donor hardware and developer realms, so they never
  // leave the operator view.
  [[nodiscard]] CapacitySnapshot redact() const {
    CapacitySnapshot out = *this;
    out.games.clear();
    out.redacted = true;
    return out;
  }
};

class CapacityPage {
 public:
  // Build the snapshot. `slot_ids` is the D1 slot-table key set the Worker
  // already has; the registry stays the authority for every number. The
  // registry reference is non-const because reading it runs the heartbeat
  // expiry sweep first, which is the honest reading: a slot whose TTL has
  // lapsed is Dead at read time, not when someone next admits a player.
  [[nodiscard]] static CapacitySnapshot build(
      poko::matchmaker::SlotRegistry& registry,
      const std::vector<std::string>& slot_ids,
      const poko::matchmaker::WakeLock& wake,
      std::uint64_t now,
      std::uint64_t last_activity_at) {
    using Slot = poko::matchmaker::SlotRegistry::Slot;
    using Source = poko::matchmaker::SlotRegistry::Source;
    using State = poko::matchmaker::SlotRegistry::State;

    CapacitySnapshot snap;
    snap.generated_at = now;
    snap.platform_ccu_used = registry.platform_ccu(now);  // sweeps, then reads

    std::map<std::string, GameSlotUsage> by_game;
    for (const std::string& id : slot_ids) {
      const Slot* slot = registry.find(id);
      if (slot == nullptr) continue;  // a stale key is not a slot
      SlotStateCounts& counts = slot->source == Source::platform ? snap.platform
                                : slot->source == Source::donated ? snap.donated
                                                                  : snap.byo;
      switch (slot->state) {
        case State::cold: ++counts.cold; break;
        case State::waking: ++counts.waking; break;
        case State::ready: ++counts.ready; break;
        case State::full: ++counts.full; break;
        case State::draining: ++counts.draining; break;
        case State::dead: ++counts.dead; break;
      }
      counts.seats_used += slot->players;
      if (slot->source == Source::platform) {
        GameSlotUsage& usage = by_game[slot->game_id];
        usage.game_id = slot->game_id;
        ++usage.platform_slots;
        usage.seats_used += slot->players;
      }
    }
    for (auto& [game_id, usage] : by_game) {
      (void)game_id;
      snap.games.push_back(usage);  // std::map iterates sorted by game_id
    }

    snap.wakes = summarize(wake.log());
    snap.last_activity_at = last_activity_at;
    const std::uint64_t deadline = last_activity_at + kSpaceInactivitySeconds;
    snap.space_asleep = now >= deadline;
    snap.seconds_until_shutdown = snap.space_asleep ? 0 : deadline - now;
    return snap;
  }

  // Wake statistics over whatever window the caller passes in. Spec 07
  // measures the median over a week; the window is the caller's choice so
  // the same code serves the page and the weekly review.
  [[nodiscard]] static WakeStats summarize(
      const std::vector<poko::matchmaker::WakeLock::WakeLog>& log) {
    using Outcome = poko::matchmaker::WakeLock::Outcome;
    WakeStats stats;
    std::vector<std::uint64_t> durations;
    durations.reserve(log.size());
    for (const auto& entry : log) {
      ++stats.attempts;
      switch (entry.outcome) {
        case Outcome::ready: {
          ++stats.ready;
          const std::uint64_t seconds =
              entry.ended_tick >= entry.started_tick
                  ? entry.ended_tick - entry.started_tick
                  : 0;
          durations.push_back(seconds);
          if (seconds > stats.slowest_seconds) stats.slowest_seconds = seconds;
          if (seconds > kWakeBootBudgetSeconds) ++stats.over_budget;
          break;
        }
        case Outcome::timeout: ++stats.timeouts; break;
        case Outcome::failed_twice: ++stats.failed_twice; break;
      }
    }
    if (!durations.empty()) {
      std::sort(durations.begin(), durations.end());
      const std::size_t mid = durations.size() / 2;
      stats.median_seconds =
          durations.size() % 2 == 1
              ? durations[mid]
              // Integer mean of the two middles, written so the sum cannot
              // overflow for any pair of tick values.
              : durations[mid - 1] + (durations[mid] - durations[mid - 1]) / 2;
    }
    return stats;
  }

  // The keep-alive the cron hits. Returns the new shutdown deadline so the
  // caller can schedule the next ping; it does not touch any slot.
  [[nodiscard]] static std::uint64_t keep_alive_deadline(std::uint64_t pinged_at) {
    return pinged_at + kSpaceInactivitySeconds;
  }
};

}  // namespace poko::ops
