// PUB-07: a client is routed to the live release when its build position
// meets the release's floor, to the newest older release (with update
// required) when it does not, and never above the rolled-back live pointer;
// sessions keep their exact word; saved state migrates only forward through
// validated steps, with the noStateChange releases contributing none. The
// file also covers the PUB-09 source-mirror plan: ref-safe tag encoding with
// a bijective decode, two deterministic assets, the workflow_dispatch
// payload, and per-field validation errors.
#include "poko/publishing/source_mirror.hpp"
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

poko::publishing::MirrorRequest mirror_request_for(const std::string& word) {
  poko::publishing::MirrorRequest request;
  request.owner = "Raft-The-Crab";
  request.repo = "poko-mirror";
  request.game_id = "game-01";
  request.word = word;
  request.source_cid = hex64('c');
  request.source_size = 1024;
  request.manifest_cid = hex64('m');
  request.manifest_size = 256;
  request.registry_sig = std::string(128, 'e');
  request.position = 3;
  request.published_at = 1'700'000'200;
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
  // PUB-08 rollbacks only move the pointer when every hop back has a
  // validated reverse transform; declare one for Update! -> WobblyMango.
  third.reverse_transform_cid = hex64('9');
  third.reverse_migration_validated = true;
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

  // --- PUB-09: the tag escapes exactly the ref-unsafe characters ---
  CHECK(publishing::encode_release_tag("Publish") == "Publish");
  CHECK(publishing::encode_release_tag("100%") == "100%25");
  CHECK(publishing::encode_release_tag("what?") == "what%3F");
  CHECK(publishing::encode_release_tag("a*b[c]d^e~f:g\\h i") ==
        "a%2Ab%5Bc%5Dd%5Ee%7Ef%3Ag%5Ch%20i");
  CHECK(publishing::encode_release_tag(std::string("\x01\x7F", 2)) == "%01%7F");
  CHECK(publishing::encode_release_tag("Update!") == "Update!");

  // --- decode inverts encode, and only encode ---
  const std::vector<std::string> mirror_words = {
      "Publish", "Update!", "WobblyMango", "100%", "what?",
      "a*b[c]d^e~f:g\\h i", std::string("\x01\x7F", 2),
  };
  for (const std::string& mirror_word : mirror_words) {
    const std::string mirror_tag = publishing::encode_release_tag(mirror_word);
    const std::optional<std::string> back =
        publishing::decode_release_tag(mirror_tag);
    CHECK(back.has_value());
    if (back.has_value()) CHECK(*back == mirror_word);
  }
  CHECK(publishing::decode_release_tag("100%25") == "100%");
  CHECK(publishing::decode_release_tag("what%3F") == "what?");
  // Escapes the encoder never emits are refused, so the mapping stays
  // bijective: lowercase hex digits, characters outside the escape set,
  // truncated escapes, and raw ref-unsafe characters.
  CHECK(!publishing::decode_release_tag("%3f").has_value());
  CHECK(!publishing::decode_release_tag("%41").has_value());
  CHECK(!publishing::decode_release_tag("a%2").has_value());
  CHECK(!publishing::decode_release_tag("a%").has_value());
  CHECK(!publishing::decode_release_tag("what?").has_value());
  CHECK(!publishing::decode_release_tag("a b").has_value());
  CHECK(!publishing::decode_release_tag("%G0").has_value());
  // Distinct words never collide into one tag, even around '%'.
  const std::vector<std::string> tricky = {
      "a/b", "a%2Fb", "a?b", "a%3Fb", "%", "%25",
  };
  for (std::size_t i = 0; i < tricky.size(); ++i) {
    for (std::size_t j = i + 1; j < tricky.size(); ++j) {
      CHECK(publishing::encode_release_tag(tricky[i]) !=
            publishing::encode_release_tag(tricky[j]));
    }
  }

  // --- PUB-09: two assets, tag, title, body, dispatch payload ---
  const publishing::MirrorRequest mirror_request =
      mirror_request_for("WobblyMango");
  const publishing::MirrorPlan mirror_plan =
      publishing::plan_source_mirror(mirror_request);
  CHECK(mirror_plan.ok());
  CHECK(mirror_plan.error == publishing::MirrorError::none);
  CHECK(mirror_plan.owner == "Raft-The-Crab");
  CHECK(mirror_plan.repo == "poko-mirror");
  CHECK(mirror_plan.game_id == "game-01");
  CHECK(mirror_plan.word == "WobblyMango");
  CHECK(mirror_plan.tag == "WobblyMango");
  CHECK(mirror_plan.title == "WobblyMango");
  CHECK(mirror_plan.assets.size() == 2);
  CHECK(mirror_plan.assets[0].name == "WobblyMango.source");
  CHECK(mirror_plan.assets[0].cid == hex64('c'));
  CHECK(mirror_plan.assets[0].size == 1024);
  CHECK(mirror_plan.assets[1].name == "WobblyMango.manifest.cbor");
  CHECK(mirror_plan.assets[1].cid == hex64('m'));
  CHECK(mirror_plan.assets[1].size == 256);
  CHECK(mirror_plan.body.find(
            "Source mirror of game-01 release WobblyMango.") == 0);
  CHECK(mirror_plan.body.find("position: 3\n") != std::string::npos);
  CHECK(mirror_plan.body.find("word: WobblyMango\n") != std::string::npos);
  CHECK(mirror_plan.body.find("source: " + hex64('c') + "\n") !=
        std::string::npos);
  CHECK(mirror_plan.body.find("manifest: " + hex64('m') + "\n") !=
        std::string::npos);
  CHECK(mirror_plan.body.find("published: 1700000200\n") != std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find("\"ref\":\"main\"") !=
        std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find("\"owner\":\"Raft-The-Crab\"") !=
        std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find("\"repo\":\"poko-mirror\"") !=
        std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find("\"tag\":\"WobblyMango\"") !=
        std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find(
            "\"registry_sig\":\"" + std::string(128, 'e') + "\"") !=
        std::string::npos);
  CHECK(mirror_plan.dispatch_payload.find(
            "\"assets\":\"[{\\\"name\\\":\\\"WobblyMango.source\\\"") !=
        std::string::npos);

  // --- the payload keeps JSON valid for words with quotes ---
  const publishing::MirrorPlan quoted =
      publishing::plan_source_mirror(mirror_request_for("a\"b"));
  CHECK(quoted.ok());
  CHECK(quoted.tag == "a\"b");  // '"' is ref-safe, so the tag keeps it
  CHECK(quoted.dispatch_payload.find("\"title\":\"a\\\"b\"") !=
        std::string::npos);

  // --- equal requests produce byte-identical plans ---
  const publishing::MirrorPlan mirror_again =
      publishing::plan_source_mirror(mirror_request_for("what?"));
  const publishing::MirrorPlan mirror_first =
      publishing::plan_source_mirror(mirror_request_for("what?"));
  CHECK(mirror_first.tag == mirror_again.tag);
  CHECK(mirror_first.body == mirror_again.body);
  CHECK(mirror_first.dispatch_payload == mirror_again.dispatch_payload);

  // --- PUB-09: field validation names its error ---
  CHECK(publishing::plan_source_mirror(mirror_request_for("")).error ==
        publishing::MirrorError::invalid_word);
  CHECK(publishing::plan_source_mirror(mirror_request_for(std::string(97, 'a')))
            .error == publishing::MirrorError::invalid_word);
  // A '.' is not a word byte, which keeps the ".." and ".lock" git-ref rules
  // out of reach without further encoding.
  CHECK(publishing::plan_source_mirror(mirror_request_for("a.b")).error ==
        publishing::MirrorError::invalid_word);
  CHECK(publishing::plan_source_mirror(mirror_request_for("..")).error ==
        publishing::MirrorError::invalid_word);
  CHECK(publishing::plan_source_mirror(mirror_request_for(".lock")).error ==
        publishing::MirrorError::invalid_word);
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.game_id.clear();
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_word);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.source_cid = hex64('c').substr(1);
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_cid);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.manifest_cid = hex64('m');
    bad.manifest_cid[0] = 'M';
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_cid);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.registry_sig.clear();
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_signature);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.registry_sig = std::string(127, 'e');
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_signature);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.registry_sig = std::string(128, 'E');
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_signature);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.owner.clear();
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.owner = std::string(40, 'a');
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.owner = "-lead";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.owner = "trail-";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.owner = "sp ace";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.repo.clear();
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.repo = ".dot";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.repo = "dot.";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    publishing::MirrorRequest bad = mirror_request_for("WobblyMango");
    bad.repo = "a..b";
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::invalid_owner);
  }
  {
    // 96 spaces pass word validation but encode to a 288-byte tag.
    publishing::MirrorRequest bad = mirror_request_for(std::string(96, ' '));
    CHECK(publishing::plan_source_mirror(bad).error ==
          publishing::MirrorError::tag_too_long);
  }

  // --- PUB-09: naming and explanations ---
  CHECK(publishing::name(publishing::MirrorError::invalid_word) ==
        "invalid_word");
  CHECK(publishing::name(publishing::MirrorError::invalid_cid) ==
        "invalid_cid");
  CHECK(publishing::name(publishing::MirrorError::invalid_signature) ==
        "invalid_signature");
  CHECK(publishing::name(publishing::MirrorError::invalid_owner) ==
        "invalid_owner");
  CHECK(publishing::name(publishing::MirrorError::tag_too_long) ==
        "tag_too_long");
  CHECK(publishing::name(static_cast<publishing::MirrorError>(99)) ==
        "unknown");
  CHECK(!publishing::studio_explanation(publishing::MirrorError::invalid_word)
             .empty());
  CHECK(!publishing::studio_explanation(publishing::MirrorError::tag_too_long)
             .empty());
  CHECK(publishing::studio_explanation(publishing::MirrorError::none).empty());

  // --- PUB-10: a taken-down game routes and resolves nothing ---
  {
    poko::publishing::ReleaseRegistry down;
    CHECK(down.register_game("down", "dev", {0x05}, 1) ==
          poko::publishing::RegistryError::none);
    CHECK(down.publish("down", request_for("publish", kKeyA, "", 0)).ok());
    poko::publishing::TakeDownRequest request;
    request.reason = poko::publishing::TakedownReason::owner_request;
    request.detail = "the developer withdrew the game";
    request.actor_id = "dev-7";
    request.taken_down_at = 1'700'000'500;
    CHECK(down.take_down("down", request).ok());
    CHECK(route_for_client(down, "down", 99).error ==
          publishing::RoutingError::taken_down);
    CHECK(resolve_word(down, "down", "publish").error ==
          publishing::RegistryError::taken_down);
    CHECK(publishing::name(publishing::RoutingError::taken_down) ==
          "taken_down");
    CHECK(!publishing::studio_explanation(publishing::RoutingError::taken_down)
               .empty());
  }

  if (failures == 0) {
    std::fprintf(stdout, "version_routing_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "version_routing_test: %d check(s) failed\n", failures);
  return 1;
}
