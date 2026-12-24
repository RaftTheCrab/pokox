// VER-05: publish validation steps in front of ReleaseRegistry::publish.
// The registry only checks structural bounds; this gate adds the policy it
// documents as "already validated": VER-02 word rules against the game's own
// release history, and the VER-03 WordKey recomputed from the game's stored
// salt. A refused request never reaches the registry, so nothing changes.
#pragma once

#include <cstdint>
#include <string_view>

#include "poko/publishing/release_registry.hpp"
#include "poko/publishing/word_validator.hpp"

namespace poko::publishing {

enum class GateStage : std::uint8_t {
  none,              // accepted and published
  unknown_game,      // no such game, nothing was checked
  word_policy,       // VER-02 refused the word; see word_error
  word_key_mismatch, // request.word_key is not the key derived from the game salt
  registry,          // ReleaseRegistry refused it; see registry_error
};

[[nodiscard]] std::string_view name(GateStage stage);

struct GateResult {
  GateStage stage{GateStage::none};
  WordError word_error{WordError::none};
  RegistryError registry_error{RegistryError::none};
  PublishResult publish;  // meaningful only when ok()

  [[nodiscard]] bool ok() const { return stage == GateStage::none; }
};

// A request is the game's first release when it names no previous word and the
// game has no releases yet; only then may it use a globally reserved word.
[[nodiscard]] GateResult publish_with_word_policy(
    ReleaseRegistry& registry, const WordReservationTable& reservations,
    std::string_view game_id, const PublishRequest& request);

}  // namespace poko::publishing
