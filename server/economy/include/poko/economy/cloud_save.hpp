// GAME-05: cloud saves and the two-hour offline cap (plan 02). The server
// holds the authoritative save; a client push is accepted only when it was
// built on the server's current revision, otherwise the conflict resolves to
// the server copy. Offline oven ticks stop accruing after kOfflineCapSeconds.
#pragma once

#include <cstdint>
#include <string>

namespace poko::economy {

inline constexpr std::int64_t kOfflineCapSeconds = 2 * 60 * 60;
inline constexpr std::int64_t kTickSeconds = 1;

// Whole ticks earned by time away, clamped at the cap; never negative.
[[nodiscard]] std::int64_t offline_ticks(std::int64_t elapsed_seconds);

// Buns an offline tick pass pays at the given oven level, saturating.
[[nodiscard]] std::int64_t offline_buns(std::int64_t elapsed_seconds,
                                        std::int64_t level);

struct SaveEnvelope {
  std::uint64_t revision = 0;
  std::uint64_t base_revision = 0;
  std::string payload;
};

enum class SaveResolution { kAccepted, kServerWins };

struct SaveSyncResult {
  SaveResolution resolution = SaveResolution::kServerWins;
  SaveEnvelope save;
};

// Accepts the client envelope only when it is a direct successor of the
// server's revision; any divergence keeps the server save.
[[nodiscard]] SaveSyncResult resolve_save(const SaveEnvelope& server,
                                          const SaveEnvelope& client);

}  // namespace poko::economy
