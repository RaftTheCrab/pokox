#include "poko/publishing/publish_gate.hpp"
#include "poko/publishing/release_registry.hpp"
#include "poko/publishing/word_key.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-06 failed: " << message << '\n';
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

struct RegistrySnapshot {
  std::optional<GameRecord> game;
  std::vector<ReleaseRecord> history;
  Resolved live;
  Resolved latest;
  std::vector<AuditEvent> audit;
};

RegistrySnapshot snapshot(const ReleaseRegistry& registry, std::string_view game_id) {
  return {
      registry.game(game_id),
      registry.history(game_id),
      registry.resolve_live(game_id),
      registry.resolve_latest(game_id),
      registry.audit_log(game_id),
  };
}

void assert_unchanged(const ReleaseRegistry& registry, std::string_view game_id,
                      const RegistrySnapshot& before, std::string_view context) {
  const RegistrySnapshot after = snapshot(registry, game_id);
  check(after.game.has_value() == before.game.has_value(), context);
  if (before.game && after.game) {
    check(after.game->live_word == before.game->live_word, context);
    check(after.game->live_position == before.game->live_position, context);
    check(after.game->live_generation == before.game->live_generation, context);
    check(after.game->taken_down == before.game->taken_down, context);
  }
  check(after.history.size() == before.history.size(), context);
  for (std::size_t i = 0; i < before.history.size(); ++i) {
    check(after.history[i].release_id == before.history[i].release_id, context);
    check(after.history[i].word == before.history[i].word, context);
    check(after.history[i].position == before.history[i].position, context);
    check(after.history[i].manifest_cid == before.history[i].manifest_cid, context);
  }
  check(after.live.error == before.live.error, context);
  check(after.live.release.word == before.live.release.word, context);
  check(after.live.release.position == before.live.release.position, context);
  check(after.latest.error == before.latest.error, context);
  check(after.latest.release.word == before.latest.release.word, context);
  check(after.latest.release.position == before.latest.release.position, context);
  check(after.audit.size() == before.audit.size(), context);
}

}  // namespace

int main() {
  const WordReservationTable reservations = seed_reservation_table();
  ReleaseRegistry registry;
  check(registry.register_game("game", "dev", kSalt, 1) == RegistryError::none,
        "register_game");

  // Failed first publish leaves zero releases, generation 0, and empty audit.
  {
    const RegistrySnapshot before = snapshot(registry, "game");
    PublishRequest bad_cid = request_for("publish", "");
    bad_cid.pkx_cid = "not-a-cid";
    check(registry.publish("game", bad_cid).error == RegistryError::invalid_cid,
          "expected invalid_cid");
    assert_unchanged(registry, "game", before, "failed first publish (invalid_cid)");

    PublishRequest bad_mig = request_for("publish", "");
    bad_mig.transform_cid = hex64('f');
    check(registry.publish("game", bad_mig).error == RegistryError::invalid_migration,
          "expected invalid_migration on first release");
    assert_unchanged(registry, "game", before, "failed first publish (invalid_migration)");
  }

  // Publish release 1 and release 2 (with a validated migration).
  const PublishResult r1 = registry.publish("game", request_for("publish", ""));
  check(r1.ok(), "publish r1");

  PublishRequest r2_req = request_for("WobblyMango", "publish");
  r2_req.transform_cid = hex64('1');
  r2_req.added_fields = {"score"};
  r2_req.migration_validated = true;
  r2_req.reverse_transform_cid = hex64('2');
  r2_req.reverse_migration_validated = true;
  const PublishResult r2 = registry.publish("game", r2_req);
  check(r2.ok(), "publish r2");

  // Various failed publishes after r2 must leave history, live, live_generation,
  // audit, and migration state untouched.
  {
    const RegistrySnapshot before = snapshot(registry, "game");
    const auto mig_before = registry.migration_path("game", "publish", "WobblyMango");
    check(mig_before.ok() && mig_before.steps.size() == 1, "mig_before");

    PublishRequest bad_prev = request_for("SteadyOlive", "publish");
    check(registry.publish("game", bad_prev).error ==
              RegistryError::previous_word_mismatch,
          "expected previous_word_mismatch");
    assert_unchanged(registry, "game", before, "previous_word_mismatch");

    PublishRequest bad_rev = request_for("SteadyOlive", "WobblyMango");
    bad_rev.revision = 4;
    check(registry.publish("game", bad_rev).error == RegistryError::invalid_revision,
          "expected invalid_revision");
    assert_unchanged(registry, "game", before, "invalid_revision");

    PublishRequest bad_sig = request_for("SteadyOlive", "WobblyMango");
    bad_sig.developer_sig = "ZZZZ";
    check(registry.publish("game", bad_sig).error == RegistryError::invalid_signature,
          "expected invalid_signature");
    assert_unchanged(registry, "game", before, "invalid_signature");

    PublishRequest bad_gate = request_for("SteadyOlive", "WobblyMango");
    bad_gate.word_key = std::string(32, '0');
    check(publish_with_word_policy(registry, reservations, "game", bad_gate).stage ==
              GateStage::word_key_mismatch,
          "expected word_key_mismatch");
    assert_unchanged(registry, "game", before, "gate word_key_mismatch");

    const auto mig_after = registry.migration_path("game", "publish", "WobblyMango");
    check(mig_after.ok() && mig_after.steps.size() == 1 &&
              mig_after.steps[0].transform_cid == mig_before.steps[0].transform_cid,
          "migration path mutated on failed publish");
    check(!registry.migration_step("game", "WobblyMango", "SteadyOlive").has_value(),
          "phantom migration step recorded");
  }

  // Publish r3 with no reverse migration; failed rollback must leave pointer,
  // generation, and audit unchanged.
  PublishRequest r3_req = request_for("SteadyOlive", "WobblyMango");
  r3_req.transform_cid = hex64('3');
  r3_req.added_fields = {"rank"};
  r3_req.migration_validated = true;
  check(registry.publish("game", r3_req).ok(), "publish r3");
  {
    const RegistrySnapshot before = snapshot(registry, "game");
    RollbackRequest rb;
    rb.to_word = "WobblyMango";
    rb.actor_id = "mod";
    rb.reason = "test";
    rb.rolled_back_at = 1'700'000'100;
    check(registry.rollback("game", rb).error ==
              RegistryError::missing_reverse_migration,
          "expected missing_reverse_migration");
    assert_unchanged(registry, "game", before, "failed rollback");
  }

  // Take down the game; subsequent publish must fail and leave state untouched.
  TakeDownRequest td;
  td.reason = TakedownReason::owner_request;
  td.actor_id = "dev";
  td.detail = "retired";
  td.taken_down_at = 1'700'000'200;
  check(registry.take_down("game", td).ok(), "take_down");
  {
    const RegistrySnapshot before = snapshot(registry, "game");
    check(registry.publish("game", request_for("CopperFinch", "SteadyOlive")).error ==
              RegistryError::taken_down,
          "expected taken_down");
    assert_unchanged(registry, "game", before, "publish after take_down");
  }

  std::cout << "VER-06 atomic publish transaction passed\n";
}
