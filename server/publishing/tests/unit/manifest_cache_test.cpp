#include "poko/publishing/manifest_cache.hpp"
#include "poko/publishing/release_registry.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::publishing;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-08 failed: " << message << '\n';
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
  ManifestKvCache cache;
  check(registry.register_game("game", "dev", {1, 2, 3}, 1) == RegistryError::none,
        "register_game");

  // Before first publish: cache stays empty.
  const CacheLookup empty_lookup = cache.resolve_live(registry, "game");
  check(!empty_lookup.hit && !empty_lookup.release.has_value(), "no release yet");
  check(!cache.contains("game"), "cache populated before release");

  // Publish v1 -> miss populates cache at generation 1, second lookup hits.
  const std::string k1(32, '1');
  const std::string k2(32, '2');
  const PublishResult v1 = registry.publish("game", request_for("publish", k1, ""));
  check(v1.ok(), "publish v1");

  const CacheLookup first_get = cache.resolve_live(registry, "game");
  check(!first_get.hit && first_get.release.has_value(), "first lookup should miss");
  check(first_get.release->manifest_cid == v1.release.manifest_cid, "v1 cid");
  check(cache.peek("game")->generation == 1, "cached generation 1");

  const CacheLookup second_get = cache.resolve_live(registry, "game");
  check(second_get.hit && second_get.release.has_value(), "second lookup should hit");
  check(second_get.release->manifest_cid == v1.release.manifest_cid, "cached v1 cid");

  // Failed publish must not bump live_generation or invalidate the cache.
  check(registry.publish("game", request_for("Bad", k2, "wrong")).error ==
            RegistryError::previous_word_mismatch,
        "failed publish");
  const CacheLookup after_failed = cache.resolve_live(registry, "game");
  check(after_failed.hit && after_failed.release->manifest_cid == v1.release.manifest_cid,
        "failed publish invalidated cache");

  // Publish v2 -> generation bumps to 2, invalidating v1's cached manifest.
  const PublishResult v2 =
      registry.publish("game", request_for("WobblyMango", k2, "publish"));
  check(v2.ok(), "publish v2");
  check(v2.release.manifest_cid != v1.release.manifest_cid, "distinct manifest cid");

  const CacheLookup after_v2 = cache.resolve_live(registry, "game");
  check(!after_v2.hit && after_v2.release.has_value(),
        "publish must invalidate old cached manifest");
  check(after_v2.release->manifest_cid == v2.release.manifest_cid,
        "cache must now hold v2 manifest");
  check(cache.peek("game")->generation == 2, "cached generation 2");

  const CacheLookup hit_v2 = cache.resolve_live(registry, "game");
  check(hit_v2.hit && hit_v2.release->manifest_cid == v2.release.manifest_cid,
        "v2 cache hit");

  // Rollback to v1 -> generation bumps to 3, invalidating v2's cached manifest.
  check(registry.rollback("game", "publish") == RegistryError::none, "rollback");
  const CacheLookup after_rb = cache.resolve_live(registry, "game");
  check(!after_rb.hit && after_rb.release.has_value(),
        "rollback must invalidate v2 cached manifest");
  check(after_rb.release->manifest_cid == v1.release.manifest_cid,
        "cache must now hold v1 manifest again");
  check(cache.peek("game")->generation == 3, "cached generation 3");

  // Takedown -> evicts cached manifest and refuses further resolution.
  TakeDownRequest td;
  td.reason = TakedownReason::owner_request;
  td.actor_id = "dev";
  td.detail = "retired";
  td.taken_down_at = 1'700'000'100;
  check(registry.take_down("game", td).ok(), "take_down");
  const CacheLookup after_td = cache.resolve_live(registry, "game");
  check(!after_td.hit && !after_td.release.has_value(),
        "taken down game must not resolve from cache");
  check(!cache.contains("game"), "taken down game must be evicted from cache");

  std::cout << "VER-08 manifest cache invalidation passed\n";
}
