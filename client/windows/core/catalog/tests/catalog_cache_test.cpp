#include "poko/client/catalog_cache.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::client;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "CLI-03 failed: " << message << '\n';
    std::exit(1);
  }
}

ReleaseManifestRef ref(std::string word, char key_digit, std::uint64_t position,
                       std::uint32_t min_client = 0, std::uint8_t revision = 0) {
  ReleaseManifestRef m;
  m.word = std::move(word);
  m.word_key = std::string(32, key_digit);
  m.position = position;
  m.min_client = min_client;
  m.revision = revision;
  return m;
}
}  // namespace

int main() {
  CatalogCache cache(/*client_build=*/120);

  // Refusals leave nothing behind.
  CatalogSnapshot bad;
  check(cache.apply(bad) == CatalogError::empty_game_id, "empty game id accepted");
  bad.game_id = "g1";
  bad.generation = 1;
  bad.versions.push_back(ref("Alpha", 'z', 1));
  bad.live_word_key = bad.versions[0].word_key;
  check(cache.apply(bad) == CatalogError::bad_word_key, "non-hex word key accepted");
  bad.versions[0].word_key = std::string(32, 'a');
  bad.versions.push_back(ref("Alpha2", 'a', 2));
  bad.live_word_key = std::string(32, 'a');
  check(cache.apply(bad) == CatalogError::duplicate_word_key, "duplicate word key accepted");
  bad.versions.pop_back();
  bad.live_word_key = std::string(32, 'b');
  check(cache.apply(bad) == CatalogError::live_not_in_list, "live pointer outside the list accepted");
  check(cache.game_count() == 0, "a refused snapshot was stored");

  // A real snapshot: three versions out of order; live is position 2.
  CatalogSnapshot s;
  s.game_id = "g1";
  s.generation = 5;
  s.versions.push_back(ref("Alpha", 'a', 1));
  s.versions.push_back(ref("Gamma", 'c', 3, /*min_client=*/150));  // needs newer client
  s.versions.push_back(ref("Beta", 'b', 2));
  s.live_word_key = std::string(32, 'b');
  check(cache.apply(s) == CatalogError::none, "valid snapshot refused");

  auto list = cache.versions("g1");
  check(list.size() == 3, "version count wrong");
  check(list[0].manifest.word == "Gamma" && list[1].manifest.word == "Beta" &&
            list[2].manifest.word == "Alpha",
        "versions not newest-first by position");
  check(list[0].needs_client_update && !list[1].needs_client_update,
        "min_client flag wrong");
  check(!list[0].is_live && list[1].is_live && !list[2].is_live, "live flag wrong");
  check(cache.live("g1")->word == "Beta", "live resolution wrong");
  check(cache.live_launchable("g1"), "live Beta should be launchable on build 120");
  check(*cache.generation("g1") == 5, "generation wrong");

  // Stale or replayed snapshot never rolls back.
  CatalogSnapshot stale = s;
  stale.generation = 5;
  stale.versions.clear();
  stale.versions.push_back(ref("Alpha", 'a', 1));
  stale.live_word_key = std::string(32, 'a');
  check(cache.apply(stale) == CatalogError::stale_generation, "same-generation replay accepted");
  stale.generation = 4;
  check(cache.apply(stale) == CatalogError::stale_generation, "older generation accepted");
  check(cache.versions("g1").size() == 3, "stale snapshot changed the list");

  // Newer snapshot: live moves to Gamma, which this client cannot launch.
  CatalogSnapshot newer = s;
  newer.generation = 6;
  newer.live_word_key = std::string(32, 'c');
  check(cache.apply(newer) == CatalogError::none, "newer snapshot refused");
  check(cache.live("g1")->word == "Gamma", "live did not move");
  check(!cache.live_launchable("g1"), "too-old client allowed to launch Gamma");

  // Hotfix revision orders above the same position.
  CatalogSnapshot hot = newer;
  hot.generation = 7;
  hot.versions.push_back(ref("Gamma", 'd', 3, 150, /*revision=*/1));
  hot.live_word_key = std::string(32, 'd');
  check(cache.apply(hot) == CatalogError::none, "hotfix snapshot refused");
  list = cache.versions("g1");
  check(list[0].manifest.revision == 1 && list[1].manifest.revision == 0,
        "hotfix revision not ordered first");

  // Entitlement filter hides but does not delete.
  CatalogSnapshot g2;
  g2.game_id = "g2";
  g2.generation = 1;
  g2.versions.push_back(ref("One", 'e', 1));
  g2.live_word_key = std::string(32, 'e');
  check(cache.apply(g2) == CatalogError::none, "g2 refused");
  auto visible = cache.visible_games({"g2"});
  check(visible.size() == 1 && visible[0] == "g2", "entitlement filter wrong");
  check(cache.game_count() == 2, "filter deleted a game");

  check(cache.forget("nope") == CatalogError::unknown_game, "forget of unknown game succeeded");
  check(cache.forget("g2") == CatalogError::none && cache.game_count() == 1, "forget failed");

  check(cache.versions("missing").empty() && !cache.live("missing"), "unknown game returned data");
  check(std::string(catalog_error_name(CatalogError::stale_generation)) == "stale_generation",
        "error name wrong");

  std::cout << "CLI-03 catalog sync and manifest cache: version list correct\n";
}
