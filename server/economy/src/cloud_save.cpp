// GAME-05 / C2: the offline cap, and the reachability bound that uses it.
#include "poko/economy/cloud_save.hpp"

#include <limits>

namespace poko::economy {
namespace {

constexpr std::int64_t kInt64Max = std::numeric_limits<std::int64_t>::max();

std::int64_t saturating_add(std::int64_t a, std::int64_t b) {
  if (a <= 0 || b <= 0) return a + b;
  if (a > kInt64Max - b) return kInt64Max;
  return a + b;
}

std::int64_t saturating_mul(std::int64_t a, std::int64_t b) {
  if (a <= 0 || b <= 0) return 0;
  if (a > kInt64Max / b) return kInt64Max;
  return a * b;
}

}  // namespace

std::int64_t offline_ticks(std::int64_t elapsed_seconds) {
  if (elapsed_seconds <= 0) return 0;
  const std::int64_t capped = elapsed_seconds < kOfflineCapSeconds
                                  ? elapsed_seconds
                                  : kOfflineCapSeconds;
  return capped / kTickSeconds;
}

std::int64_t offline_buns(std::int64_t elapsed_seconds, std::int64_t level) {
  if (level <= 0) return 0;
  const std::int64_t ticks = offline_ticks(elapsed_seconds);
  if (ticks > kInt64Max / level) return kInt64Max;
  return ticks * level;
}

std::int64_t max_bun_gain(const SaveEnvelope& server,
                          const SaveEnvelope& client) {
  const std::int64_t elapsed = client.produced_at - server.produced_at;
  if (elapsed < 0) return 0;
  // The oven bakes at the level the window started at. A level bought during
  // the window is paid for out of the same buns, so crediting the lower rate
  // is the conservative bound.
  const std::int64_t baked = offline_buns(elapsed, server.state.level);
  const std::int64_t clicked = client.state.clicks - server.state.clicks;
  if (clicked <= 0) return baked;
  // rate() in bakery_click.mute is 1 + level; the highest level in the window
  // is the client's, which bounds the per-click payout from above.
  const std::int64_t level = client.state.level > 0 ? client.state.level : 0;
  return saturating_add(baked, saturating_mul(clicked, level + 1));
}

SaveSyncResult resolve_save(const SaveEnvelope& server,
                            const SaveEnvelope& client,
                            std::int64_t now_seconds) {
  SaveSyncResult result;
  result.resolution = SaveResolution::kServerWins;
  result.save = server;
  if (client.base_revision != server.revision ||
      client.revision != server.revision + 1) {
    return result;
  }

  // Lineage holds, so the payload itself has to be reachable. Everything below
  // keeps the server copy and says why.
  result.resolution = SaveResolution::kRejectedImpossible;
  if (client.state.buns < 0 || client.state.level < 0 ||
      client.state.clicks < 0) {
    return result;
  }
  if (client.produced_at < server.produced_at) return result;
  if (client.produced_at > now_seconds) return result;
  // Buns fall when the player buys an oven, but neither counter ever does.
  if (client.state.level < server.state.level) return result;
  if (client.state.clicks < server.state.clicks) return result;

  const std::int64_t elapsed = client.produced_at - server.produced_at;
  // Both saves sit inside their own second, so the window is inclusive.
  const std::int64_t window = elapsed + 1;
  const std::int64_t clicked = client.state.clicks - server.state.clicks;
  if (clicked > saturating_mul(window, kMaxClicksPerSecond)) return result;
  if (client.state.buns > server.state.buns) {
    const std::int64_t gained = client.state.buns - server.state.buns;
    if (gained > max_bun_gain(server, client)) return result;
  }

  result.resolution = SaveResolution::kAccepted;
  result.save = client;
  return result;
}

}  // namespace poko::economy
