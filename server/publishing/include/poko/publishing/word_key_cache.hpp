// VER-16: KV cache for WordKey -> release lookups.
//
// VER-08's ManifestKvCache only caches the *live* manifest for a game. A
// client that joined at an older word, the matchmaker filtering slots by exact
// word, and Studio's history view all resolve releases by word or WordKey, and
// each of those walks the registry today.
//
// This cache stores per-game word and WordKey lookups behind a single epoch
// token. The epoch is (live_generation, release_count): a publish bumps both,
// a rollback bumps live_generation, and a takedown is handled explicitly by
// evicting the game. When the epoch moves, the whole bucket for that game is
// dropped rather than individual keys, so a stale release can never survive a
// pointer move. That is deliberately coarse: correctness over hit rate, since
// publishes are rare and lookups are hot.
#pragma once

#include "poko/publishing/release_registry.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace poko::publishing {

// The registry state a cached bucket was built against.
struct RegistryEpoch {
  std::uint64_t live_generation{0};
  std::uint64_t release_count{0};

  [[nodiscard]] bool operator==(const RegistryEpoch& other) const = default;
};

struct WordKeyLookup {
  bool hit{false};
  std::optional<ReleaseRecord> release;

  [[nodiscard]] bool ok() const { return release.has_value(); }
};

struct WordKeyCacheStats {
  std::uint64_t hits{0};
  std::uint64_t misses{0};
  std::uint64_t invalidations{0};
};

class WordKeyCache {
 public:
  // Resolves a release by its word. A taken-down game resolves nothing and is
  // evicted; an unknown word is a miss and is never cached as a negative.
  [[nodiscard]] WordKeyLookup resolve_word(const ReleaseRegistry& registry,
                                           std::string_view game_id,
                                           std::string_view word) {
    Bucket* bucket = bucket_for(registry, game_id);
    if (bucket == nullptr) return {};

    const std::string key(word);
    if (const auto it = bucket->by_word.find(key); it != bucket->by_word.end()) {
      ++stats_.hits;
      return {true, it->second};
    }

    ++stats_.misses;
    for (const auto& release : registry.history(game_id)) {
      if (release.word == word) {
        bucket->by_word.emplace(key, release);
        bucket->by_word_key.emplace(release.word_key, release);
        return {false, release};
      }
    }
    return {};
  }

  // Resolves a release by its 32-hex WordKey.
  [[nodiscard]] WordKeyLookup resolve_word_key(const ReleaseRegistry& registry,
                                               std::string_view game_id,
                                               std::string_view word_key) {
    Bucket* bucket = bucket_for(registry, game_id);
    if (bucket == nullptr) return {};

    const std::string key(word_key);
    if (const auto it = bucket->by_word_key.find(key);
        it != bucket->by_word_key.end()) {
      ++stats_.hits;
      return {true, it->second};
    }

    ++stats_.misses;
    for (const auto& release : registry.history(game_id)) {
      if (release.word_key == word_key) {
        bucket->by_word.emplace(release.word, release);
        bucket->by_word_key.emplace(key, release);
        return {false, release};
      }
    }
    return {};
  }

  void invalidate(std::string_view game_id) {
    if (buckets_.erase(std::string(game_id)) > 0) ++stats_.invalidations;
  }

  [[nodiscard]] std::size_t cached_entries(std::string_view game_id) const {
    const auto it = buckets_.find(std::string(game_id));
    if (it == buckets_.end()) return 0;
    return it->second.by_word.size();
  }

  [[nodiscard]] std::optional<RegistryEpoch> epoch(std::string_view game_id) const {
    const auto it = buckets_.find(std::string(game_id));
    if (it == buckets_.end()) return std::nullopt;
    return it->second.epoch;
  }

  [[nodiscard]] const WordKeyCacheStats& stats() const { return stats_; }

  void reset_stats() { stats_ = {}; }

 private:
  struct Bucket {
    RegistryEpoch epoch;
    std::unordered_map<std::string, ReleaseRecord> by_word;
    std::unordered_map<std::string, ReleaseRecord> by_word_key;
  };

  // Returns the live bucket for a game, creating or clearing it when the
  // registry epoch moved. Returns nullptr for an unknown, taken-down or
  // unpublished game, evicting any bucket it held.
  Bucket* bucket_for(const ReleaseRegistry& registry, std::string_view game_id) {
    const std::string key(game_id);
    const auto game = registry.game(game_id);
    if (!game || game->taken_down || game->live_generation == 0) {
      if (buckets_.erase(key) > 0) ++stats_.invalidations;
      return nullptr;
    }

    const RegistryEpoch now{game->live_generation,
                            static_cast<std::uint64_t>(registry.history(game_id).size())};

    auto [it, inserted] = buckets_.try_emplace(key);
    if (inserted) {
      it->second.epoch = now;
      return &it->second;
    }
    if (!(it->second.epoch == now)) {
      it->second.by_word.clear();
      it->second.by_word_key.clear();
      it->second.epoch = now;
      ++stats_.invalidations;
    }
    return &it->second;
  }

  std::unordered_map<std::string, Bucket> buckets_;
  WordKeyCacheStats stats_;
};

}  // namespace poko::publishing
