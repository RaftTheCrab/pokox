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
    std::cerr << "VER-07 failed: " << message << '\n';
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
  check(registry.register_game("game", "dev", {1, 2, 3}, 1) == RegistryError::none,
        "register_game");

  const std::string k1(32, '1');
  const std::string k2(32, '2');
  const std::string k3(32, '3');
  const std::string k4(32, '4');
  const std::string k5(32, '5');

  check(registry.publish("game", request_for("publish", k1, "")).ok(), "publish v1");

  // Missing transform_cid on a schema-changing release is refused at publish.
  PublishRequest missing_transform = request_for("WobblyMango", k2, "publish");
  missing_transform.added_fields = {"gold"};
  check(registry.publish("game", missing_transform).error ==
            RegistryError::invalid_migration,
        "schema change without transform_cid must fail");

  // Unvalidated migration step blocks forward migration_path.
  PublishRequest unvalidated = request_for("WobblyMango", k2, "publish");
  unvalidated.transform_cid = hex64('1');
  unvalidated.added_fields = {"gold"};
  unvalidated.migration_validated = false;
  unvalidated.reverse_transform_cid = hex64('2');
  unvalidated.reverse_migration_validated = false;
  check(registry.publish("game", unvalidated).ok(), "publish unvalidated v2");

  const MigrationPath blocked_fwd =
      registry.migration_path("game", "publish", "WobblyMango");
  check(!blocked_fwd.ok() && blocked_fwd.error == MigrationError::unvalidated_migration &&
            blocked_fwd.steps.empty(),
        "unvalidated forward migration must block path");

  // Unvalidated reverse migration blocks reverse_migration_path and rollback.
  const MigrationPath blocked_rev =
      registry.reverse_migration_path("game", "WobblyMango", "publish");
  check(!blocked_rev.ok() &&
            blocked_rev.error == MigrationError::unvalidated_reverse_migration,
        "unvalidated reverse migration must block reverse path");
  check(registry.rollback("game", "publish") ==
            RegistryError::unvalidated_reverse_migration,
        "rollback must fail on unvalidated reverse migration");

  // Build a separate game with a valid multi-hop graph including a noStateChange hop.
  check(registry.register_game("valid_game", "dev", {4, 5, 6}, 2) == RegistryError::none,
        "register valid_game");
  check(registry.publish("valid_game", request_for("publish", k1, "")).ok(), "v1");

  PublishRequest v2 = request_for("WobblyMango", k2, "publish");
  v2.transform_cid = hex64('1');
  v2.added_fields = {"gold"};
  v2.migration_validated = true;
  v2.reverse_transform_cid = hex64('2');
  v2.reverse_migration_validated = true;
  check(registry.publish("valid_game", v2).ok(), "v2");

  // Explicit noStateChange hop.
  PublishRequest v3 = request_for("SteadyOlive", k3, "WobblyMango");
  check(registry.publish("valid_game", v3).ok(), "v3 noStateChange");

  PublishRequest v4 = request_for("CopperFinch", k4, "SteadyOlive");
  v4.transform_cid = hex64('3');
  v4.added_fields = {"level"};
  v4.removed_fields = {"legacy_xp"};
  v4.migration_validated = true;
  v4.reverse_transform_cid = hex64('4');
  v4.reverse_migration_validated = true;
  check(registry.publish("valid_game", v4).ok(), "v4");

  const MigrationPath valid_fwd =
      registry.migration_path("valid_game", "publish", "CopperFinch");
  check(valid_fwd.ok(), "valid multi-hop forward path");
  check(valid_fwd.steps.size() == 2, "noStateChange hop skipped in forward path");
  check(valid_fwd.steps[0].from_word == "publish" &&
            valid_fwd.steps[0].to_word == "WobblyMango",
        "first forward hop");
  check(valid_fwd.steps[1].from_word == "SteadyOlive" &&
            valid_fwd.steps[1].to_word == "CopperFinch",
        "second forward hop");

  check(registry.migration_path("valid_game", "CopperFinch", "publish").error ==
            MigrationError::no_migration_path,
        "backward direction rejected for forward migration_path");
  check(registry.migration_path("valid_game", "publish", "UnknownWord").error ==
            MigrationError::unknown_word,
        "unknown word rejected");

  const MigrationPath valid_rev =
      registry.reverse_migration_path("valid_game", "CopperFinch", "publish");
  check(valid_rev.ok() && valid_rev.steps.size() == 2, "valid reverse path");
  check(valid_rev.steps[0].to_word == "CopperFinch" &&
            valid_rev.steps[1].to_word == "WobblyMango",
        "reverse path is newest-hop-first");
  check(registry.rollback("valid_game", "publish") == RegistryError::none,
        "valid rollback succeeds");

  // Missing reverse migration on a subsequent release blocks rollback across it.
  PublishRequest v5 = request_for("SilverLark", k5, "publish");
  v5.transform_cid = hex64('5');
  v5.added_fields = {"clan"};
  v5.migration_validated = true;
  check(registry.publish("valid_game", v5).ok(), "v5 without reverse");
  check(registry.rollback("valid_game", "publish") ==
            RegistryError::missing_reverse_migration,
        "missing reverse migration blocks rollback");

  std::cout << "VER-07 migration graph validation passed\n";
}
