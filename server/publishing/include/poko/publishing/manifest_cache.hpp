// VER-08: KV manifest cache keyed on ReleaseRegistry's live_generation.
// A publish, rollback, or takedown changes live_generation (or taken_down),
// invalidating the cached live manifest so stale entries are never served.
#pragma once

#include "poko/publishing/release_registry.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace poko::publishing {

struct CachedManifestEntry {
  std::uint64_t generation{0};
  ReleaseRecord release;
};

struct CacheLookup {
  bool hit{false};
  std::optional<ReleaseRecord> release;
};

class ManifestKvCache {
 public:
  // Resolves the live release for `game_id`, returning a cached entry when
  // `live_generation` matches and refreshing/invalidating when it changed.
  [[nodiscard]] CacheLookup resolve_live(const ReleaseRegistry& registry,
                                         std::string_view game_id) {
    const std::string key(game_id);
    const auto game = registry.game(game_id);
    if (!game || game->taken_down || game->live_generation == 0) {
      entries_.erase(key);
      return {};
    }

    if (const auto it = entries_.find(key);
        it != entries_.end() && it->second.generation == game->live_generation) {
      return {true, it->second.release};
    }

    const Resolved live = registry.resolve_live(game_id);
    if (!live.ok()) {
      entries_.erase(key);
      return {};
    }

    entries_[key] = CachedManifestEntry{game->live_generation, live.release};
    return {false, live.release};
  }

  void invalidate(std::string_view game_id) { entries_.erase(std::string(game_id)); }

  [[nodiscard]] bool contains(std::string_view game_id) const {
    return entries_.contains(std::string(game_id));
  }

  [[nodiscard]] std::optional<CachedManifestEntry> peek(std::string_view game_id) const {
    const auto it = entries_.find(std::string(game_id));
    if (it == entries_.end()) return std::nullopt;
    return it->second;
  }

 private:
  std::unordered_map<std::string, CachedManifestEntry> entries_;
};

}  // namespace poko::publishing
