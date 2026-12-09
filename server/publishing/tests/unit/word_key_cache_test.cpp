#include "poko/publishing/word_key_cache.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-16 failed: " << message << '\n';
    std::exit(1);
  }
}
std::string hex(char value) { return std::string(64, value); }
std::string key(char value) { return std::string(32, value); }
PublishRequest request(std::string word, char value) {
  PublishRequest r;
  r.word = std::move(word);
  r.word_key = key(value);
  r.pkx_cid = hex(value);
  r.pkb_hash = hex(value);
  r.source_cid = hex(value);
  r.developer_sig = "aa";
  r.registry_sig = "bb";
  r.published_at = 1;
  return r;
}
}  // namespace

int main() {
  ReleaseRegistry registry;
  check(registry.register_game("game", "dev", {1, 2, 3}, 1) == RegistryError::none,
        "game registration");
  check(registry.publish("game", request("alpha", 'a')).ok(), "publish alpha");

  WordKeyKvCache cache(2, 10);
  auto cold = cache.resolve(registry, "game", key('a'), 100);
  check(!cold.cache_hit && cold.release && cold.release->word == "alpha", "cold lookup");
  auto hot = cache.resolve(registry, "game", key('a'), 101);
  check(hot.cache_hit && hot.release, "hot lookup");

  auto missing = cache.resolve(registry, "game", key('b'), 102);
  check(!missing.cache_hit && !missing.release, "negative lookup");
  check(cache.resolve(registry, "game", key('b'), 103).cache_hit,
        "negative result cached");

  PublishRequest bravo = request("bravo", 'b');
  bravo.previous_word = "alpha";
  check(registry.publish("game", bravo).ok(), "publish bravo");
  check(!cache.resolve(registry, "game", key('b'), 104).release,
        "negative cache remains until explicit publish invalidation");
  cache.invalidate_game("game");
  auto refreshed = cache.resolve(registry, "game", key('b'), 105);
  check(!refreshed.cache_hit && refreshed.release && refreshed.release->word == "bravo",
        "publish invalidation refreshes WordKey");

  check(cache.resolve(registry, "game", key('a'), 116).release.has_value(),
        "expired entry refreshes from registry");
  (void)cache.resolve(registry, "game", key('c'), 117);
  check(cache.size() <= 2, "capacity bound");

  std::cout << "VER-16 WordKey KV cache passed\n";
}
