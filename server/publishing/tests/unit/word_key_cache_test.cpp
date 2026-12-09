#include "poko/publishing/word_key_cache.hpp"
#include "poko/publishing/release_registry.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

using namespace poko::publishing;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-16 failed: " << message << '\n';
    std::exit(1);
  }
}

std::string hex64(char seed) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (int i = 0; i < 64; ++i) {
    out.push_back(kDigits[(static_cast<unsigned>(seed) + i * 7) % 16]);
  }
  return out;
}

PublishRequest request_for(std::string word, std::string key, std::string previous) {
  PublishRequest request;
  request.word = std::move(word);
  request.word_key = std::move(key);
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = std::move(previous);
  request.published_at = 1'700'000'000;
  return request;
}

}  // namespace

int main() {
  ReleaseRegistry registry;
  WordKeyCache cache;
  check(registry.register_game("game", "dev", {1, 2, 3}, 1) == RegistryError::none,
        "register_game");

  // Nothing published: no bucket, no cached entries.
  check(!cache.resolve_word(registry, "game", "anything").ok(), "no release yet");
  check(cache.cached_entries("game") == 0, "bucket before first publish");

  const std::string k1(32, '1');
  const std::string k2(32, '2');

  check(registry.publish("game", request_for("publish", k1, "")).ok(), "publish v1");

  // First lookup misses and populates both indexes.
  const WordKeyLookup miss = cache.resolve_word(registry, "game", "publish");
  check(!miss.hit && miss.ok(), "first word lookup should miss");
  check(miss.release->word_key == k1, "v1 word key");
  check(cache.cached_entries("game") == 1, "one cached entry");
  check(cache.stats().misses == 1 && cache.stats().hits == 0, "stats after miss");

  // Second lookup hits, and the WordKey index was warmed by the word lookup.
  const WordKeyLookup hit = cache.resolve_word(registry, "game", "publish");
  check(hit.hit && hit.ok(), "second word lookup should hit");
  const WordKeyLookup key_hit = cache.resolve_word_key(registry, "game", k1);
  check(key_hit.hit && key_hit.release->word == "publish", "word key index warmed");
  check(cache.stats().hits == 2, "two hits recorded");

  // An unknown word is a miss and is never cached as a negative entry.
  check(!cache.resolve_word(registry, "game", "ghost").ok(), "unknown word");
  check(cache.cached_entries("game") == 1, "negative result must not be cached");

  const auto epoch_v1 = cache.epoch("game");
  check(epoch_v1 && epoch_v1->live_generation == 1 && epoch_v1->release_count == 1,
        "epoch after v1");

  // Publishing bumps the epoch, so every cached word for the game is dropped.
  check(registry.publish("game", request_for("WobblyMango", k2, "publish")).ok(),
        "publish v2");
  const WordKeyLookup after_publish = cache.resolve_word(registry, "game", "publish");
  check(!after_publish.hit && after_publish.ok(),
        "publish must invalidate cached word entries");
  check(cache.stats().invalidations >= 1, "invalidation counted");
  const auto epoch_v2 = cache.epoch("game");
  check(epoch_v2 && epoch_v2->live_generation == 2 && epoch_v2->release_count == 2,
        "epoch after v2");

  // Warm both words, then roll back: live_generation moves, bucket clears.
  check(cache.resolve_word(registry, "game", "WobblyMango").ok(), "warm v2");
  check(cache.cached_entries("game") == 2, "two cached entries");
  check(registry.rollback("game", "publish") == RegistryError::none, "rollback");
  const WordKeyLookup after_rollback =
      cache.resolve_word(registry, "game", "WobblyMango");
  check(!after_rollback.hit && after_rollback.ok(),
        "rollback must invalidate cached word entries");
  // The rolled-back release is still resolvable: routing refuses it, the cache
  // does not pretend it never existed.
  check(after_rollback.release->word_key == k2, "rolled-back release still readable");

  // Takedown evicts the whole bucket and resolves nothing afterwards.
  TakeDownRequest td;
  td.reason = TakedownReason::owner_request;
  td.actor_id = "dev";
  td.detail = "retired";
  td.taken_down_at = 1'700'000'100;
  check(registry.take_down("game", td).ok(), "take_down");
  check(!cache.resolve_word(registry, "game", "publish").ok(),
        "taken down game must not resolve");
  check(!cache.resolve_word_key(registry, "game", k1).ok(),
        "taken down game must not resolve by key");
  check(cache.cached_entries("game") == 0, "taken down game evicted");

  // An unknown game never creates a bucket.
  check(!cache.resolve_word(registry, "missing", "publish").ok(), "unknown game");
  check(cache.cached_entries("missing") == 0, "unknown game bucket");

  std::cout << "VER-16 WordKey cache invalidation passed\n";
}
