#include "poko/publishing/publish_gate.hpp"
#include "poko/publishing/release_registry.hpp"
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
    std::cerr << "VER-15 failed: " << message << '\n';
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

const std::vector<std::uint8_t> kSalt{0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0};

PublishRequest request_for(const std::string& word, const std::string& previous,
                           std::uint8_t revision) {
  PublishRequest request;
  request.word = word;
  request.word_key = derive_word_key_v1(kSalt, word).value_or("");
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = previous;
  request.published_at = 1'700'000'000 + revision;
  request.revision = revision;
  return request;
}

}  // namespace

int main() {
  const WordReservationTable reservations = seed_reservation_table();
  ReleaseRegistry registry;
  check(registry.register_game("game", "dev", kSalt, 1) == RegistryError::none,
        "register_game");

  // Initial release at revision 0.
  const GateResult v1 = publish_with_word_policy(
      registry, reservations, "game", request_for("WobblyMango", "", 0));
  check(v1.ok() && v1.publish.release.position == 1 &&
            v1.publish.release.revision == 0,
        "initial release rev 0");

  // Hotfix 1..3 on the same word without picking a new word.
  std::vector<std::string> cids{v1.publish.release.manifest_cid};
  for (std::uint8_t rev = 1; rev <= kMaxRevision; ++rev) {
    const GateResult hf = publish_with_word_policy(
        registry, reservations, "game",
        request_for("WobblyMango", "WobblyMango", rev));
    check(hf.ok(), "hotfix publish failed");
    check(hf.publish.release.word == "WobblyMango", "hotfix changed word");
    check(hf.publish.release.word_key == v1.publish.release.word_key,
          "hotfix changed word_key");
    check(hf.publish.release.position == static_cast<std::uint64_t>(rev) + 1,
          "hotfix position not monotonic");
    check(hf.publish.release.revision == rev, "hotfix revision not stored");

    // Verify revision is encoded into the manifest / CID.
    ReleaseManifest expected_manifest;
    expected_manifest.game_id = "game";
    expected_manifest.word = "WobblyMango";
    expected_manifest.position = hf.publish.release.position;
    expected_manifest.word_key = hf.publish.release.word_key;
    expected_manifest.pkx_cid = hex64('a');
    expected_manifest.pkb_hash = hex64('b');
    expected_manifest.source_cid = hex64('c');
    expected_manifest.developer_sig = std::string(128, 'd');
    expected_manifest.registry_sig = std::string(128, 'e');
    expected_manifest.published_at = 1'700'000'000 + rev;
    expected_manifest.previous_word = "WobblyMango";
    expected_manifest.revision = rev;
    check(manifest_cid(expected_manifest) == hf.publish.release.manifest_cid,
          "manifest CID does not reflect revision byte");

    for (const auto& prev_cid : cids) {
      check(prev_cid != hf.publish.release.manifest_cid,
            "hotfix produced duplicate manifest CID");
    }
    cids.push_back(hf.publish.release.manifest_cid);
  }

  // Revision 4 exceeds FIX F7 cap of 3.
  const GateResult over_cap = publish_with_word_policy(
      registry, reservations, "game", request_for("WobblyMango", "WobblyMango", 4));
  check(over_cap.stage == GateStage::registry &&
            over_cap.registry_error == RegistryError::invalid_revision,
        "revision > 3 must fail with invalid_revision");

  // Reusing same/lower revision on the live word is refused.
  const GateResult non_monotonic_rev = publish_with_word_policy(
      registry, reservations, "game", request_for("WobblyMango", "WobblyMango", 2));
  check(non_monotonic_rev.stage == GateStage::registry &&
            non_monotonic_rev.registry_error == RegistryError::duplicate_word,
        "non-increasing revision on same word must fail");

  // Advancing to a new word resets revision to 0, and declaring a migration on a
  // hotfix is refused.
  const GateResult v2 = publish_with_word_policy(
      registry, reservations, "game", request_for("SteadyOlive", "WobblyMango", 0));
  check(v2.ok() && v2.publish.release.revision == 0 &&
            v2.publish.release.position == 5,
        "new word after hotfixes");

  PublishRequest hotfix_with_mig = request_for("SteadyOlive", "SteadyOlive", 1);
  hotfix_with_mig.transform_cid = hex64('f');
  hotfix_with_mig.migration_validated = true;
  check(registry.publish("game", hotfix_with_mig).error ==
            RegistryError::invalid_migration,
        "hotfix declaring schema migration must fail");

  // Reusing an older non-live word with revision > 0 is still refused.
  check(registry.publish("game", request_for("WobblyMango", "SteadyOlive", 1)).error ==
            RegistryError::duplicate_word,
        "older non-live word must not be hotfixable");

  std::cout << "VER-15 revision byte hotfix publishing passed\n";
}
