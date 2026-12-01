// PUB-07: a client is routed to the live release when its build position
// meets the release's floor, to the newest older release (with update
// required) when it does not, and never above the rolled-back live pointer;
// sessions keep their exact word; saved state migrates only forward through
// validated steps, with the noStateChange releases contributing none.
#include "poko/publishing/version_routing.hpp"

#include <cstdint>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                       \
  do {                                                    \
    if (!(cond)) {                                        \
      std::fprintf(stderr, "FAIL line %d: %s\n",          \
                   __LINE__, #cond);                      \
      ++failures;                                         \
    }                                                     \
  } while (false)

std::string hex64(char seed) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (int i = 0; i < 64; ++i) {
    out.push_back(kDigits[(static_cast<unsigned>(seed) + i * 7) % 16]);
  }
  return out;
}

poko::publishing::PublishRequest request_for(const std::string& word,
                                             const std::string& word_key,
                                             const std::string& previous_word,
                                             std::uint64_t min_client_pos) {
  poko::publishing::PublishRequest request;
  request.word = word;
  request.word_key = word_key;
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = previous_word;
  request.published_at = 1'700'000'200;
  request.min_client_pos = min_client_pos;
  return request;
}

const std::string kKeyA = std::string(24, '0') + "abcdef01";
const std::string kKeyB = std::string(24, '1') + "abcdef02";
const std::string kKeyC = std::string(24, '2') + "abcdef03";
const std::string kKeyD = std::string(24, '3') + "abcdef04";

}  // namespace

int main() {
  using namespace poko;

  publishing::ReleaseRegistry registry;
  CHECK(registry.register_game("game", "dev", {0x01}, 1) == publishing::RegistryError::none);
  CHECK(registry.register_game("empty", "dev", {0x02}, 1) == publishing::RegistryError::none);

  CHECK(registry.publish("game", request_for("publish", kKeyA, "", 0)).ok());
  CHECK(registry.publish("game", request_for("Update!", kKeyB, "publish", 5)).ok());
  publishing::PublishRequest third = request_for("WobblyMango", kKeyC, "Update!", 9);
  third.transform_cid = hex64('f');
  third.added_fields = {"Score"};
  third.migration_validated = true;
  CHECK(registry.publish("game", third).ok());

  // --- routing by client build position ---
  const publishing::ClientRoute oldest = publishing::route_for_client(registry, "game", 0);
  CHECK(oldest.ok());
  CHECK(oldest.kind == publishing::RouteKind::fallback);
  CHECK(oldest.release.word == "publish");
  CHECK(oldest.update_required);

  const publishing::ClientRoute middle = publishing::route_for_client(registry, "game", 5);
  CHECK(middle.release.word == "Update!");
  CHECK(middle.kind == publishing::RouteKind::fallback);
  CHECK(middle.update_required);

  const publishing::ClientRoute almost = publishing::route_for_client(registry, "game", 8);
  CHECK(almost.release.word == "Update!");

  const publishing::ClientRoute current = publishing::route_for_client(registry, "game", 9);
  CHECK(current.kind == publishing::RouteKind::live);
  CHECK(current.release.word == "WobblyMango");
  CHECK(!current.update_required);

  const publishing::ClientRoute newest = publishing::route_for_client(registry, "game", 100);
  CHECK(newest.release.word == "WobblyMango");
  CHECK(!newest.update_required);

  CHECK(publishing::route_for_client(registry, "empty", 5).error ==
        publishing::RoutingError::no_release);
  CHECK(publishing::route_for_client(registry, "other", 5).error ==
        publishing::RoutingError::unknown_game);

  // --- a client below every floor has no route ---
  CHECK(registry.register_game("floor", "dev", {0x03}, 1) == publishing::RegistryError::none);
  CHECK(registry.publish("floor", request_for("Hi", kKeyD, "", 4)).ok());
  const publishing::ClientRoute blocked = publishing::route_for_client(registry, "floor", 0);
  CHECK(blocked.error == publishing::RoutingError::no_compatible_release);
  CHECK(blocked.update_required);

  // --- sessions keep their exact word, even after a rollback ---
  CHECK(registry.rollback("game", "publish") == publishing::RegistryError::none);
  const publishing::ClientRoute after_rollback = publishing::route_for_client(registry, "game", 9);
  CHECK(after_rollback.kind == publishing::RouteKind::live);
  CHECK(after_rollback.release.word == "publish");  // never above the pointer
  CHECK(!after_rollback.update_required);
  const publishing::Resolved session = publishing::resolve_word(registry, "game", "WobblyMango");
  CHECK(session.ok());
  CHECK(session.release.position == 3);
  CHECK(publishing::resolve_word(registry, "game", "nope").error ==
        publishing::RegistryError::unknown_word);
  CHECK(publishing::resolve_word(registry, "other", "publish").error ==
        publishing::RegistryError::unknown_game);

  // --- migration path: forward through declared steps only ---
  const publishing::MigrationPath full = registry.migration_path("game", "publish", "WobblyMango");
  CHECK(full.ok());
  CHECK(full.steps.size() == 1);
  CHECK(full.steps[0].from_word == "Update!");
  CHECK(full.steps[0].to_word == "WobblyMango");
  CHECK(full.steps[0].transform_cid == hex64('f'));
  CHECK(full.steps[0].added_fields.size() == 1);
  CHECK(full.steps[0].added_fields[0] == "Score");
  CHECK(full.steps[0].validated);

  const publishing::MigrationPath noop = registry.migration_path("game", "publish", "Update!");
  CHECK(noop.ok());
  CHECK(noop.steps.empty());  // noStateChange contributes nothing
  CHECK(registry.migration_path("game", "publish", "publish").ok());
  CHECK(registry.migration_path("game", "WobblyMango", "publish").error ==
        publishing::MigrationError::no_migration_path);
  CHECK(registry.migration_path("game", "publish", "nope").error ==
        publishing::MigrationError::unknown_word);
  CHECK(registry.migration_path("other", "publish", "Update!").error ==
        publishing::MigrationError::unknown_game);
  CHECK(registry.migration_step("game", "Update!", "WobblyMango").has_value());
  CHECK(!registry.migration_step("game", "publish", "Update!").has_value());

  // --- an unvalidated step blocks the path ---
  CHECK(registry.register_game("draft", "dev", {0x04}, 1) == publishing::RegistryError::none);
  CHECK(registry.publish("draft", request_for("Alpha", kKeyA, "", 0)).ok());
  publishing::PublishRequest beta = request_for("Beta", kKeyB, "Alpha", 0);
  beta.transform_cid = hex64('9');
  beta.removed_fields = {"Old"};
  beta.migration_validated = false;
  CHECK(registry.publish("draft", beta).ok());
  const publishing::MigrationPath draft = registry.migration_path("draft", "Alpha", "Beta");
  CHECK(draft.error == publishing::MigrationError::unvalidated_migration);
  CHECK(draft.steps.empty());

  // --- publish-time migration declaration ---
  publishing::PublishRequest first_change = request_for("Gamma", kKeyC, "", 0);
  first_change.transform_cid = hex64('8');
  CHECK(registry.publish("draft", first_change).error ==
        publishing::RegistryError::invalid_migration);
  publishing::PublishRequest no_transform = request_for("Delta", kKeyC, "Beta", 0);
  no_transform.added_fields = {"Score"};
  CHECK(registry.publish("draft", no_transform).error ==
        publishing::RegistryError::invalid_migration);
  publishing::PublishRequest bad_transform = request_for("Delta", kKeyC, "Beta", 0);
  bad_transform.transform_cid = "nothex";
  CHECK(registry.publish("draft", bad_transform).error ==
        publishing::RegistryError::invalid_cid);
  CHECK(registry.history("draft").back().word == "Beta");

  // --- release records carry the routing data ---
  const std::vector<publishing::ReleaseRecord> history = registry.history("game");
  CHECK(history.size() == 3);
  CHECK(history[1].min_client_pos == 5);
  CHECK(!history[1].declares_migration);
  CHECK(history[2].min_client_pos == 9);
  CHECK(history[2].declares_migration);

  // --- naming and explanations ---
  CHECK(publishing::name(publishing::RoutingError::no_compatible_release) ==
        "no_compatible_release");
  CHECK(publishing::name(static_cast<publishing::RoutingError>(99)) == "unknown");
  CHECK(publishing::name(publishing::MigrationError::unvalidated_migration) ==
        "unvalidated_migration");
  CHECK(publishing::name(static_cast<publishing::MigrationError>(99)) == "unknown");
  CHECK(publishing::name(publishing::RegistryError::invalid_migration) ==
        "invalid_migration");
  CHECK(!publishing::studio_explanation(publishing::RoutingError::no_release).empty());
  CHECK(!publishing::studio_explanation(publishing::MigrationError::missing_migration).empty());
  CHECK(!publishing::studio_explanation(publishing::RegistryError::invalid_migration).empty());
  CHECK(publishing::studio_explanation(publishing::MigrationError::none).empty());

  if (failures == 0) {
    std::fprintf(stdout, "version_routing_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "version_routing_test: %d check(s) failed\n", failures);
  return 1;
}
