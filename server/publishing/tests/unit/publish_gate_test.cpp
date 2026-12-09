#include "poko/publishing/publish_gate.hpp"

#include "poko/publishing/word_key.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-05 failed: " << message << '\n';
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

const std::vector<std::uint8_t> kSalt{0x31, 0x41, 0x59, 0x26, 0x53, 0x58, 0x97, 0x93};

PublishRequest request_for(const std::string& word, const std::string& previous) {
  PublishRequest request;
  request.word = word;
  request.word_key = derive_word_key_v1(kSalt, word).value_or("");
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = previous;
  request.published_at = 1'700'000'000;
  return request;
}

}  // namespace

int main() {
  const WordReservationTable reservations = seed_reservation_table();
  ReleaseRegistry registry;
  check(registry.register_game("game", "dev", kSalt, 1) == RegistryError::none,
        "register_game");

  check(publish_with_word_policy(registry, reservations, "nope",
                                 request_for("Update!", "")).stage ==
            GateStage::unknown_game,
        "unknown game not reported");

  // Word policy runs first and leaves the registry untouched.
  const GateResult bad_chars =
      publish_with_word_policy(registry, reservations, "game", request_for("Bad@Word", ""));
  check(bad_chars.stage == GateStage::word_policy &&
            bad_chars.word_error == WordError::disallowed_char,
        "bad charset not refused by the gate");
  check(registry.history("game").empty(), "refused word reached the registry");

  // A tampered WordKey is refused even though the registry would accept its shape.
  PublishRequest forged = request_for("publish", "");
  forged.word_key = std::string(32, '0');
  check(publish_with_word_policy(registry, reservations, "game", forged).stage ==
            GateStage::word_key_mismatch,
        "forged WordKey accepted");
  check(registry.history("game").empty(), "forged key reached the registry");

  // First-release exception: the globally reserved word is allowed once.
  const GateResult first =
      publish_with_word_policy(registry, reservations, "game", request_for("publish", ""));
  check(first.ok() && first.publish.release.position == 1, "first release refused");

  // After that, it is reserved again, and positions keep increasing.
  check(publish_with_word_policy(registry, reservations, "game",
                                 request_for("publish", "publish")).word_error ==
            WordError::globally_reserved,
        "reserved word reused after the first release");
  const GateResult second = publish_with_word_policy(
      registry, reservations, "game", request_for("WobblyMango", "publish"));
  check(second.ok() && second.publish.release.position == 2, "second release refused");
  check(publish_with_word_policy(registry, reservations, "game",
                                 request_for("WobblyMango", "WobblyMango")).word_error ==
            WordError::duplicate_word,
        "duplicate word accepted");

  // Registry failures are reported under their own stage, with the registry's code.
  const GateResult stale = publish_with_word_policy(
      registry, reservations, "game", request_for("SteadyOlive", "publish"));
  check(stale.stage == GateStage::registry &&
            stale.registry_error == RegistryError::previous_word_mismatch,
        "registry refusal not surfaced");
  check(registry.history("game").size() == 2, "rejected publish changed history");
  check(name(GateStage::word_key_mismatch) == "word_key_mismatch", "stage name");

  std::cout << "VER-05 publish gate passed\n";
}
