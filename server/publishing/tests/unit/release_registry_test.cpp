// PUB-05: releases are word-versioned registry rows with an append-only
// position, the live pointer names a written release at all times, rollback
// moves the pointer without deleting anything, and the stored manifest cid is
// the SHA-256 of the canonical CBOR manifest bytes.
#include "poko/publishing/release_registry.hpp"

#include "poko/foundation/cbor.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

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

const std::string kKey1 = std::string(24, '0') + "abcdef01";
const std::string kKey2 = std::string(24, '1') + "abcdef02";
const std::string kKey3 = std::string(24, '2') + "abcdef03";

const std::string kKey4 = std::string(24, '3') + "abcdef04";
const std::string kKey5 = std::string(24, '4') + "abcdef05";

poko::publishing::PublishRequest request_for(const std::string& word,
                                             const std::string& word_key,
                                             const std::string& previous_word,
                                             std::uint8_t revision = 0) {
  poko::publishing::PublishRequest request;
  request.word = word;
  request.word_key = word_key;
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = previous_word;
  request.caps = 0x5;
  request.limits = 7;
  request.published_at = 1'700'000'000;
  request.revision = revision;
  return request;
}

}  // namespace

int main() {
  using namespace poko;
  using namespace poko::publishing;

  // --- manifest encoding: canonical, deterministic, decodable ---
  ReleaseManifest manifest;
  manifest.game_id = "game";
  manifest.word = "publish";
  manifest.position = 1;
  manifest.word_key = kKey1;
  manifest.pkx_cid = hex64('a');
  manifest.pkb_hash = hex64('b');
  manifest.source_cid = hex64('c');
  manifest.developer_sig = std::string(128, 'd');
  manifest.registry_sig = std::string(128, 'e');
  manifest.caps = 0x5;
  manifest.limits = 7;
  manifest.published_at = 1'700'000'000;
  manifest.previous_word = "";

  const std::vector<std::uint8_t> bytes = encode_manifest(manifest);
  CHECK(!bytes.empty());
  CHECK(bytes == encode_manifest(manifest));  // deterministic

  const cbor::Result decoded = cbor::decode(
      {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
  CHECK(decoded.error == cbor::Error::none);
  CHECK(decoded.value.type == cbor::Type::map);
  bool saw_word = false;
  bool saw_position = false;
  bool saw_caps = false;
  for (const cbor::Member& entry : decoded.value.entries) {
    if (entry.first.type == cbor::Type::text && entry.first.string &&
        entry.second.type == cbor::Type::uint) {
      if (*entry.first.string == "position") saw_position = entry.second.u == 1;
      if (*entry.first.string == "caps") saw_caps = entry.second.u == 0x5;
    }
    if (entry.first.type == cbor::Type::text && entry.first.string &&
        entry.second.type == cbor::Type::text && entry.second.string) {
      if (*entry.first.string == "word") saw_word = *entry.second.string == "publish";
    }
  }
  CHECK(saw_word);
  CHECK(saw_position);
  CHECK(saw_caps);

  const std::string cid = manifest_cid(manifest);
  CHECK(cid.size() == 64);
  CHECK(cid == manifest_cid(manifest));  // same tree, same hash
  auto tweaked = manifest;
  tweaked.position = 2;
  CHECK(manifest_cid(tweaked) != cid);

  // --- registry error naming ---
  CHECK(name(RegistryError::duplicate_word) == "duplicate_word");
  CHECK(!studio_explanation(RegistryError::duplicate_word).empty());
  CHECK(studio_explanation(RegistryError::none).empty());
  CHECK(name(static_cast<RegistryError>(200)) == "unknown");

  // --- game registration ---
  ReleaseRegistry registry;
  CHECK(registry.register_game("", "dev", {0x01}, 1) == RegistryError::invalid_game);
  CHECK(registry.register_game("game", "", {0x01}, 1) == RegistryError::invalid_game);
  CHECK(registry.register_game("game", "dev", {}, 1) == RegistryError::invalid_game);
  CHECK(registry.register_game("game", "dev", {0x01, 0x02}, 1) == RegistryError::none);
  CHECK(registry.register_game("game", "dev2", {0x03}, 2) == RegistryError::duplicate_game);
  CHECK(registry.game("game").has_value());
  CHECK(!registry.game("other").has_value());
  CHECK(registry.history("other").empty());

  // --- first publish: validation ---
  CHECK(registry.publish("other", request_for("publish", kKey1, ""))
            .error == RegistryError::unknown_game);
  CHECK(registry.publish("game", request_for("", kKey1, ""))
            .error == RegistryError::empty_word);
  CHECK(registry.publish("game", request_for(std::string(97, 'w'), kKey1, ""))
            .error == RegistryError::word_too_long);
  CHECK(registry.publish("game", request_for("publish", "nothex", ""))
            .error == RegistryError::invalid_word_key);
  CHECK(registry.publish("game", request_for("publish", std::string(31, '0'), ""))
            .error == RegistryError::invalid_word_key);
  CHECK(registry.publish("game", request_for("publish", std::string(32, 'A'), ""))
            .error == RegistryError::invalid_word_key);
  CHECK(registry.publish("game", request_for("publish", kKey1, "publish"))
            .error == RegistryError::previous_word_mismatch);  // nothing live yet

  auto bad_cid = request_for("publish", kKey1, "");
  bad_cid.pkx_cid = "not-a-cid";
  CHECK(registry.publish("game", bad_cid).error == RegistryError::invalid_cid);
  auto bad_sig = request_for("publish", kKey1, "");
  bad_sig.registry_sig = std::string(128, 'G');  // uppercase
  CHECK(registry.publish("game", bad_sig).error == RegistryError::invalid_signature);
  auto odd_sig = request_for("publish", kKey1, "");
  odd_sig.developer_sig = std::string(127, 'd');
  CHECK(registry.publish("game", odd_sig).error == RegistryError::invalid_signature);
  CHECK(registry.publish("game", request_for("publish", kKey1, "", 4))
            .error == RegistryError::invalid_revision);

  // --- first publish: accepted, pointer moves ---
  const PublishResult first = registry.publish("game", request_for("publish", kKey1, ""));
  CHECK(first.ok());
  CHECK(first.release.position == 1);
  CHECK(first.release.word == "publish");
  CHECK(first.release.previous_word.empty());
  CHECK(first.release.published_at == 1'700'000'000);
  CHECK(first.release.manifest_cid == cid);     // the manifest encoded above
  CHECK(first.manifest_bytes == bytes);

  const Resolved live1 = registry.resolve_live("game");
  CHECK(live1.ok());
  CHECK(live1.release.word == "publish");
  CHECK(registry.resolve_latest("game").release.word == "publish");
  CHECK(registry.game("game")->live_word == "publish");
  CHECK(registry.game("game")->live_position == 1);

  // --- second publish: chaining and uniqueness ---
  CHECK(registry.publish("game", request_for("Update!", kKey2, ""))
            .error == RegistryError::previous_word_mismatch);  // live is "publish"
  CHECK(registry.publish("game", request_for("publish", kKey1, "publish"))
            .error == RegistryError::duplicate_word);
  CHECK(registry.publish("game", request_for("Update!", kKey1, "publish"))
            .error == RegistryError::duplicate_word_key);

  const PublishResult second =
      registry.publish("game", request_for("Update!", kKey2, "publish", 3));
  CHECK(second.ok());
  CHECK(second.release.position == 2);
  CHECK(second.release.previous_word == "publish");
  CHECK(second.release.revision == 3);

  // --- rollback: pointer moves, nothing is deleted ---
  CHECK(registry.rollback("game", "nope") == RegistryError::unknown_word);
  CHECK(registry.rollback("game", "Update!") == RegistryError::not_earlier);
  CHECK(registry.rollback("game", "publish") == RegistryError::none);
  const Resolved live2 = registry.resolve_live("game");
  CHECK(live2.ok());
  CHECK(live2.release.word == "publish");
  CHECK(live2.release.position == 1);
  CHECK(registry.game("game")->live_position == 1);
  const Resolved latest = registry.resolve_latest("game");
  CHECK(latest.release.word == "Update!");  // latest stays put
  CHECK(latest.release.position == 2);

  const std::vector<ReleaseRecord> releases = registry.history("game");
  CHECK(releases.size() == 2);  // rollback deleted nothing
  CHECK(releases[0].word == "publish");
  CHECK(releases[1].word == "Update!");

  // --- the publish chain continues from the rolled-back pointer ---
  const PublishResult third =
      registry.publish("game", request_for("WobblyMango", kKey3, "publish"));
  CHECK(third.ok());
  CHECK(third.release.position == 3);
  CHECK(third.release.previous_word == "publish");

  // --- empty and unknown games ---
  CHECK(registry.register_game("empty", "dev", {0x09}, 3) == RegistryError::none);
  CHECK(registry.resolve_live("empty").error == RegistryError::no_release);
  CHECK(registry.resolve_latest("empty").error == RegistryError::no_release);
  CHECK(registry.rollback("empty", "publish") == RegistryError::no_release);
  CHECK(registry.resolve_live("other").error == RegistryError::unknown_game);
  CHECK(registry.resolve_latest("other").error == RegistryError::unknown_game);
  CHECK(registry.rollback("other", "publish") == RegistryError::unknown_game);
  CHECK(registry.history("empty").empty());

  // --- PUB-08: rollback across schema changes needs reverse migrations ---
  CHECK(name(RegistryError::missing_reverse_migration) ==
        "missing_reverse_migration");
  CHECK(name(RegistryError::unvalidated_reverse_migration) ==
        "unvalidated_reverse_migration");
  CHECK(!studio_explanation(RegistryError::missing_reverse_migration).empty());
  CHECK(!studio_explanation(RegistryError::unvalidated_reverse_migration).empty());
  CHECK(name(MigrationError::no_reverse_path) == "no_reverse_path");
  CHECK(name(MigrationError::missing_reverse_migration) ==
        "missing_reverse_migration");
  CHECK(name(MigrationError::unvalidated_reverse_migration) ==
        "unvalidated_reverse_migration");
  CHECK(!studio_explanation(MigrationError::no_reverse_path).empty());
  CHECK(!studio_explanation(MigrationError::missing_reverse_migration).empty());
  CHECK(!studio_explanation(MigrationError::unvalidated_reverse_migration).empty());

  // game's chain: publish(1) -> Update!(2) -> rollback -> WobblyMango(3); add
  // a no-stateChange release, then one with a validated reverse migration.
  CHECK(registry.publish("game", request_for("SteadyOlive", kKey4, "WobblyMango"))
            .ok());
  auto migrated = request_for("MangoRush", kKey5, "SteadyOlive");
  migrated.transform_cid = hex64('f');
  migrated.added_fields = {"hp_bonus"};
  migrated.removed_fields = {"score"};
  migrated.migration_validated = true;
  migrated.reverse_transform_cid = hex64('9');
  migrated.reverse_migration_validated = true;
  CHECK(registry.publish("game", migrated).ok());
  CHECK(registry.game("game")->live_generation == 6);
  CHECK(registry.game("game")->live_word == "MangoRush");

  // Rolling back to SteadyOlive crosses the schema change, whose declared
  // reverse step is validated: one step, from the older word up.
  RollbackResult down_one = registry.rollback("game", RollbackRequest{"SteadyOlive"});
  CHECK(down_one.ok());
  CHECK(down_one.from_release.word == "MangoRush");
  CHECK(down_one.to_release.word == "SteadyOlive");
  CHECK(down_one.reverse_steps.size() == 1);
  CHECK(down_one.reverse_steps[0].from_word == "SteadyOlive");
  CHECK(down_one.reverse_steps[0].to_word == "MangoRush");
  CHECK(down_one.reverse_steps[0].reverse_transform_cid == hex64('9'));
  CHECK(down_one.reverse_steps[0].added_fields.size() == 1);
  CHECK(down_one.reverse_steps[0].added_fields[0] == "hp_bonus");
  CHECK(registry.game("game")->live_word == "SteadyOlive");
  CHECK(registry.game("game")->live_generation == 7);

  // Rolling back to "publish" crosses only no-stateChange hops: no steps.
  RollbackRequest rich;
  rich.to_word = "publish";
  rich.actor_id = "moderator-7";
  rich.reason = "restoring the pre-migration word";
  rich.rolled_back_at = 1'700'000'500;
  RollbackResult down_two = registry.rollback("game", rich);
  CHECK(down_two.ok());
  CHECK(down_two.reverse_steps.empty());
  CHECK(registry.game("game")->live_word == "publish");
  CHECK(registry.game("game")->live_generation == 8);
  CHECK(registry.history("game").size() == 5);  // rollback deleted nothing
  CHECK(registry.resolve_latest("game").release.word == "MangoRush");

  // The audit trail: the earlier PUB-05 rollback wrote the first row, then one
  // row per rollback above, in sequence order.
  const std::vector<AuditEvent> audit = registry.audit_log("game");
  CHECK(audit.size() == 3);
  CHECK(audit[0].action == "rollback");
  CHECK(audit[0].from_word == "Update!");
  CHECK(audit[0].to_word == "publish");
  CHECK(audit[0].actor_id.empty());
  CHECK(audit[1].sequence == audit[0].sequence + 1);
  CHECK(audit[1].from_word == "MangoRush");
  CHECK(audit[1].to_word == "SteadyOlive");
  CHECK(audit[1].actor_id.empty());
  CHECK(audit[2].sequence == audit[1].sequence + 1);
  CHECK(audit[2].from_word == "SteadyOlive");
  CHECK(audit[2].to_word == "publish");
  CHECK(audit[2].actor_id == "moderator-7");
  CHECK(audit[2].reason == "restoring the pre-migration word");
  CHECK(audit[2].at == 1'700'000'500);
  CHECK(registry.audit_log("other").empty());

  // A schema change without a declared reverse blocks rollback and leaves the
  // pointer, generation and audit trail untouched.
  CHECK(registry.register_game("blocked", "dev", {0x07}, 5) == RegistryError::none);
  CHECK(registry.publish("blocked", request_for("r1", kKey1, "")).ok());
  auto no_reverse = request_for("r2", kKey2, "r1");
  no_reverse.transform_cid = hex64('f');
  no_reverse.added_fields = {"level"};
  no_reverse.migration_validated = true;
  CHECK(registry.publish("blocked", no_reverse).ok());
  CHECK(registry.publish("blocked", request_for("r3", kKey3, "r2")).ok());
  RollbackResult blocked = registry.rollback("blocked", RollbackRequest{"r1"});
  CHECK(blocked.error == RegistryError::missing_reverse_migration);
  CHECK(registry.game("blocked")->live_word == "r3");
  CHECK(registry.game("blocked")->live_generation == 3);
  CHECK(registry.audit_log("blocked").empty());
  CHECK(registry.reverse_migration_path("blocked", "r3", "r1").error ==
        MigrationError::missing_reverse_migration);
  // The hop that declared no change still rolls back on its own.
  CHECK(registry.rollback("blocked", "r2") == RegistryError::none);
  CHECK(registry.game("blocked")->live_word == "r2");

  // An unvalidated reverse step blocks rollback too.
  CHECK(registry.register_game("unvalidated", "dev", {0x08}, 6) ==
        RegistryError::none);
  CHECK(registry.publish("unvalidated", request_for("a1", kKey1, "")).ok());
  auto unvalidated_step = request_for("a2", kKey2, "a1");
  unvalidated_step.transform_cid = hex64('f');
  unvalidated_step.migration_validated = true;
  unvalidated_step.reverse_transform_cid = hex64('9');
  unvalidated_step.reverse_migration_validated = false;
  CHECK(registry.publish("unvalidated", unvalidated_step).ok());
  RollbackResult not_validated =
      registry.rollback("unvalidated", RollbackRequest{"a1"});
  CHECK(not_validated.error == RegistryError::unvalidated_reverse_migration);
  CHECK(registry.game("unvalidated")->live_word == "a2");
  CHECK(registry.audit_log("unvalidated").empty());

  // Publish-time checks on the reverse declaration.
  CHECK(registry.register_game("badreverse", "dev", {0x0a}, 7) ==
        RegistryError::none);
  CHECK(registry.publish("badreverse", request_for("b1", kKey1, "")).ok());
  auto bad_hex = request_for("b2", kKey2, "b1");
  bad_hex.transform_cid = hex64('f');
  bad_hex.migration_validated = true;
  bad_hex.reverse_transform_cid = "not-hex";
  CHECK(registry.publish("badreverse", bad_hex).error ==
        RegistryError::invalid_cid);
  auto reverse_without_change = request_for("b2", kKey2, "b1");
  reverse_without_change.reverse_transform_cid = hex64('9');
  CHECK(registry.publish("badreverse", reverse_without_change).error ==
        RegistryError::invalid_migration);
  auto validate_without_transform = request_for("b2", kKey2, "b1");
  validate_without_transform.reverse_migration_validated = true;
  CHECK(registry.publish("badreverse", validate_without_transform).error ==
        RegistryError::invalid_migration);

  // The reverse path walks newest hop first and refuses the forward direction.
  CHECK(registry.register_game("pathed", "dev", {0x0b}, 8) == RegistryError::none);
  CHECK(registry.publish("pathed", request_for("c1", kKey1, "")).ok());
  auto c2 = request_for("c2", kKey2, "c1");
  c2.transform_cid = hex64('1');
  c2.migration_validated = true;
  c2.reverse_transform_cid = hex64('2');
  c2.reverse_migration_validated = true;
  CHECK(registry.publish("pathed", c2).ok());
  auto c3 = request_for("c3", kKey3, "c2");
  c3.transform_cid = hex64('3');
  c3.migration_validated = true;
  c3.reverse_transform_cid = hex64('4');
  c3.reverse_migration_validated = true;
  CHECK(registry.publish("pathed", c3).ok());
  const MigrationPath newest_first =
      registry.reverse_migration_path("pathed", "c3", "c1");
  CHECK(newest_first.ok());
  CHECK(newest_first.steps.size() == 2);
  CHECK(newest_first.steps[0].from_word == "c2");
  CHECK(newest_first.steps[0].to_word == "c3");
  CHECK(newest_first.steps[1].from_word == "c1");
  CHECK(newest_first.steps[1].to_word == "c2");
  CHECK(registry.reverse_migration_path("pathed", "c2", "c2").ok());
  CHECK(registry.reverse_migration_path("pathed", "c1", "c2").error ==
        MigrationError::no_reverse_path);
  CHECK(registry.reverse_migration_path("pathed", "c1", "nope").error ==
        MigrationError::unknown_word);
  CHECK(registry.reverse_migration_path("nope", "c1", "c2").error ==
        MigrationError::unknown_game);
  CHECK(registry.reverse_migration_path("pathed", "c1", "nope").steps.empty());

  // --- PUB-10: takedown removes the game from routing and preserves history ---
  {
    ReleaseRegistry ledger;
    CHECK(ledger.register_game("taken", "dev", {0x01}, 1) == RegistryError::none);
    CHECK(ledger.publish("taken", request_for("publish", kKey1, "")).ok());
    CHECK(ledger.publish("taken", request_for("update", kKey2, "publish")).ok());
    const std::size_t releases_before = ledger.history("taken").size();

    TakeDownRequest request;
    request.reason = TakedownReason::dmca;
    request.detail = "rights notice from the claimant";
    request.actor_id = "mod-42";
    request.taken_down_at = 1'700'000'400;
    const TakeDownResult taken = ledger.take_down("taken", request);
    CHECK(taken.ok());
    CHECK(taken.record.game_id == "taken");
    CHECK(taken.record.reason == TakedownReason::dmca);
    CHECK(taken.record.live_word == "update");
    CHECK(taken.record.refund_basis_points == kTakedownRefundBasisPoints);
    CHECK(ledger.game("taken")->taken_down);
    CHECK(ledger.resolve_live("taken").error == RegistryError::taken_down);
    CHECK(ledger.resolve_latest("taken").error == RegistryError::taken_down);
    CHECK(ledger.publish("taken", request_for("third", kKey3, "update")).error ==
          RegistryError::taken_down);
    CHECK(ledger.rollback("taken", "publish") == RegistryError::taken_down);
    // Nothing is deleted: the releases and the audit trail stay, and the
    // takedown appended exactly one row.
    CHECK(ledger.history("taken").size() == releases_before);
    const std::vector<AuditEvent> takedown_audit = ledger.audit_log("taken");
    CHECK(!takedown_audit.empty());
    CHECK(takedown_audit.back().action == "takedown");
    CHECK(takedown_audit.back().from_word == "update");
    CHECK(takedown_audit.back().actor_id == "mod-42");
    CHECK(takedown_audit.back().reason == "dmca: rights notice from the claimant");
    CHECK(takedown_audit.back().at == 1'700'000'400);
    CHECK(ledger.takedown("taken")->detail == "rights notice from the claimant");

    // A second takedown is refused and appends nothing.
    CHECK(ledger.take_down("taken", request).error ==
          TakedownError::already_taken_down);
    CHECK(ledger.audit_log("taken").size() == takedown_audit.size());

    // Request validation names its error and changes nothing.
    TakeDownRequest bad;
    bad.detail = "why";
    bad.actor_id = "mod-42";
    CHECK(ledger.take_down("nope", bad).error == TakedownError::unknown_game);
    CHECK(ledger.register_game("valid", "dev", {0x02}, 2) == RegistryError::none);
    CHECK(ledger.publish("valid", request_for("publish", kKey1, "")).ok());
    TakeDownRequest missing_detail = bad;
    missing_detail.detail.clear();
    CHECK(ledger.take_down("valid", missing_detail).error ==
          TakedownError::empty_detail);
    missing_detail.detail = "why";
    missing_detail.actor_id.clear();
    CHECK(ledger.take_down("valid", missing_detail).error ==
          TakedownError::empty_actor);
    missing_detail.actor_id = "mod-42";
    missing_detail.reason = static_cast<TakedownReason>(99);
    CHECK(ledger.take_down("valid", missing_detail).error ==
          TakedownError::invalid_reason);
    CHECK(!ledger.takedown("valid").has_value());
    CHECK(!ledger.game("valid")->taken_down);
    CHECK(ledger.audit_log("valid").empty());

    // The player-facing surface is the reason code and its sentence, never the
    // actor or the detail.
    CHECK(name(TakedownReason::dmca) == "dmca");
    CHECK(name(TakedownReason::owner_request) == "owner_request");
    CHECK(!player_explanation(TakedownReason::malware).empty());
    CHECK(player_explanation(static_cast<TakedownReason>(99)).empty());
    CHECK(name(TakedownError::already_taken_down) == "already_taken_down");
    CHECK(!studio_explanation(TakedownError::invalid_price).empty());
    CHECK(studio_explanation(TakedownError::none).empty());
  }

  // --- PUB-10: the refund plan is balanced, floored and deterministic ---
  {
    const std::vector<SharePosition> positions = {{"player-a", 500},
                                                  {"player-b", 100}};
    const RefundPlan plan = plan_takedown_refunds("taken", 24'500, positions);
    CHECK(plan.ok());
    CHECK(plan.game_id == "taken");
    CHECK(plan.last_price_milli == 24'500);
    CHECK(plan.intents.size() == 2);
    CHECK(plan.intents[0].player_id == "player-a");
    CHECK(plan.intents[0].shares == 500);
    // 500 shares * 24.5 Pokoins * 85% = 10412.5, floored per player.
    CHECK(plan.intents[0].pkoins == 10'412);
    CHECK(plan.intents[1].pkoins == 2'082);
    CHECK(plan.total_pkoins == 12'494);
    CHECK(plan.treasury_delta == -12'494);
    CHECK(plan.treasury_delta + plan.total_pkoins == 0);

    const RefundPlan again = plan_takedown_refunds("taken", 24'500, positions);
    CHECK(again.total_pkoins == plan.total_pkoins);
    CHECK(again.intents[1].pkoins == plan.intents[1].pkoins);

    // 10 shares at 1 Pokoin: 8.5 floors to 8.
    CHECK(plan_takedown_refunds("taken", 1'000, {{"p", 10}}).intents[0].pkoins ==
          8);
    CHECK(plan_takedown_refunds("taken", 24'500, {}).ok());
    CHECK(plan_takedown_refunds("taken", 24'500, {}).total_pkoins == 0);
    CHECK(plan_takedown_refunds("taken", 0, positions).error ==
          TakedownError::invalid_price);
    CHECK(plan_takedown_refunds("taken", -1, positions).error ==
          TakedownError::invalid_price);
    CHECK(plan_takedown_refunds("taken", 24'500, {{"p", 0}}).error ==
          TakedownError::invalid_shares);
    CHECK(plan_takedown_refunds("taken", 24'500, {{"", 5}}).error ==
          TakedownError::empty_player);
    CHECK(plan_takedown_refunds("taken", 24'500, {{"p", 5}, {"p", 5}}).error ==
          TakedownError::duplicate_player);
    CHECK(plan_takedown_refunds("taken", 1'000'000'000,
                                {{"p", 1'000'000'000}})
              .error == TakedownError::amount_overflow);
  }

  if (failures == 0) {
    std::fprintf(stdout, "release_registry_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "release_registry_test: %d check(s) failed\n", failures);
  return 1;
}
