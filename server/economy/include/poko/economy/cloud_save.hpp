// GAME-05: cloud saves and the two-hour offline cap (plan 02). The server
// holds the authoritative save; a client push is accepted only when it was
// built on the server's current revision, otherwise the conflict resolves to
// the server copy. Offline oven ticks stop accruing after kOfflineCapSeconds.
//
// C2 (plan 05 ServerOwned, plan 14 "server state always wins"): lineage alone
// does not make a payload true. An accepted successor must also be reachable
// from the server state: time cannot run backwards or overtake now, progress
// counters cannot fall, and the bun gain cannot exceed what the capped offline
// bake plus a bounded click rate could have produced in the elapsed window. An
// unreachable save keeps the server copy and reports kRejectedImpossible, so
// the caller can raise suspicion instead of silently discarding it.
#pragma once

#include <cstdint>
#include <string>

namespace poko::economy {

inline constexpr std::int64_t kOfflineCapSeconds = 2 * 60 * 60;
inline constexpr std::int64_t kTickSeconds = 1;

// The fastest sustained click rate the server will credit, per second.
inline constexpr std::int64_t kMaxClicksPerSecond = 20;

// Whole ticks earned by time away, clamped at the cap; never negative.
[[nodiscard]] std::int64_t offline_ticks(std::int64_t elapsed_seconds);

// Buns an offline tick pass pays at the given oven level, saturating.
[[nodiscard]] std::int64_t offline_buns(std::int64_t elapsed_seconds,
                                        std::int64_t level);

// The Bakery fields the server owns; they mirror the @state block of
// assets/rules/bakery_click.mute.
struct SaveState {
  std::int64_t buns = 0;
  std::int64_t level = 0;
  std::int64_t clicks = 0;
};

struct SaveEnvelope {
  std::uint64_t revision = 0;
  std::uint64_t base_revision = 0;
  // Seconds on the server clock at which this payload was produced.
  std::int64_t produced_at = 0;
  SaveState state;
  std::string payload;
};

enum class SaveResolution { kAccepted, kServerWins, kRejectedImpossible };

struct SaveSyncResult {
  SaveResolution resolution = SaveResolution::kServerWins;
  SaveEnvelope save;
};

// The largest bun gain the window between the two saves could have produced:
// the capped offline bake at the starting oven level, plus rate() for each
// click the client claims. Callers bound the click count first.
[[nodiscard]] std::int64_t max_bun_gain(const SaveEnvelope& server,
                                        const SaveEnvelope& client);

// Accepts the client envelope only when it is a direct successor of the
// server's revision AND its state is reachable from the server's by
// now_seconds. A broken lineage keeps the server save as kServerWins; a
// lineage-valid but unreachable payload keeps it as kRejectedImpossible.
[[nodiscard]] SaveSyncResult resolve_save(const SaveEnvelope& server,
                                          const SaveEnvelope& client,
                                          std::int64_t now_seconds);

}  // namespace poko::economy
