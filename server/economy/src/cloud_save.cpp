#include "poko/economy/cloud_save.hpp"

#include <limits>

namespace poko::economy {

std::int64_t offline_ticks(std::int64_t elapsed_seconds) {
  if (elapsed_seconds <= 0) return 0;
  const std::int64_t capped = elapsed_seconds < kOfflineCapSeconds
                                  ? elapsed_seconds
                                  : kOfflineCapSeconds;
  return capped / kTickSeconds;
}

std::int64_t offline_buns(std::int64_t elapsed_seconds, std::int64_t level) {
  if (level <= 0) return 0;
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  const std::int64_t ticks = offline_ticks(elapsed_seconds);
  if (ticks > kMax / level) return kMax;
  return ticks * level;
}

SaveSyncResult resolve_save(const SaveEnvelope& server,
                            const SaveEnvelope& client) {
  SaveSyncResult result;
  if (client.base_revision == server.revision &&
      client.revision == server.revision + 1) {
    result.resolution = SaveResolution::kAccepted;
    result.save = client;
    return result;
  }
  result.resolution = SaveResolution::kServerWins;
  result.save = server;
  return result;
}

}  // namespace poko::economy
