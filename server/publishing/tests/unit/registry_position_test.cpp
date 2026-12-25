#include "poko/publishing/release_registry.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-04 failed: " << message << '\n';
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

PublishRequest request_for(std::string word, std::string key,
                           std::string previous) {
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
  check(registry.register_game("game", "dev", {1, 2, 3}, 1) ==
            RegistryError::none,
        "register_game");

  const std::string k1(32, '1');
  const std::string k2(32, '2');
  const std::string k3(32, '3');
  const PublishResult first = registry.publish("game", request_for("publish", k1, ""));
  const PublishResult second =
      registry.publish("game", request_for("Update!", k2, "publish"));
  check(first.ok() && first.release.position == 1, "first position");
  check(second.ok() && second.release.position == 2, "second position");
  check(registry.resolve_live("game").release.position == 2, "live at second");
  check(registry.resolve_latest("game").release.position == 2, "latest at second");

  check(registry.rollback("game", "publish") == RegistryError::none,
        "rollback to first");
  check(registry.resolve_live("game").release.position == 1,
        "rollback did not move live");
  check(registry.resolve_latest("game").release.position == 2,
        "rollback moved latest");
  check(registry.history("game").size() == 2, "rollback deleted history");

  const PublishResult branch =
      registry.publish("game", request_for("WobblyMango", k3, "publish"));
  check(branch.ok() && branch.release.position == 3,
        "position reused after rollback");
  check(registry.resolve_live("game").release.position == 3,
        "publish did not move live atomically");
  check(registry.resolve_latest("game").release.position == 3,
        "latest is not highest position");

  const auto history = registry.history("game");
  check(history.size() == 3, "history size");
  for (std::size_t i = 0; i < history.size(); ++i) {
    check(history[i].position == i + 1, "positions not monotonic");
  }
  check(history[2].previous_word == "publish",
        "branch previous word is not rolled-back live word");

  std::cout << "VER-04 registry positions monotonic passed\n";
}
