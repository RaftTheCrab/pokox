#include "poko/publishing/publish_gate.hpp"

#include "poko/publishing/word_key.hpp"

#include <string>
#include <vector>

namespace poko::publishing {

std::string_view name(GateStage stage) {
  switch (stage) {
    case GateStage::none: return "none";
    case GateStage::unknown_game: return "unknown_game";
    case GateStage::word_policy: return "word_policy";
    case GateStage::word_key_mismatch: return "word_key_mismatch";
    case GateStage::registry: return "registry";
  }
  return "unknown";
}

GateResult publish_with_word_policy(ReleaseRegistry& registry,
                                    const WordReservationTable& reservations,
                                    std::string_view game_id,
                                    const PublishRequest& request) {
  GateResult result;
  const auto game = registry.game(game_id);
  if (!game) {
    result.stage = GateStage::unknown_game;
    result.registry_error = RegistryError::unknown_game;
    return result;
  }

  const bool is_hotfix = !game->live_word.empty() &&
                         request.word == game->live_word &&
                         request.previous_word == game->live_word &&
                         request.revision > 0;
  if (!is_hotfix) {
    const std::vector<ReleaseRecord> history = registry.history(game_id);
    std::vector<std::string> existing_words;
    existing_words.reserve(history.size());
    for (const ReleaseRecord& release : history) existing_words.push_back(release.word);

    WordValidationRequest word_request;
    word_request.word = request.word;
    word_request.game_id = game_id;
    word_request.is_first_release = request.previous_word.empty() && history.empty();
    const WordError word_error = validate_word(word_request, reservations, existing_words);
    if (word_error != WordError::none) {
      result.stage = GateStage::word_policy;
      result.word_error = word_error;
      return result;
    }
  }

  const auto expected = derive_word_key_v1(game->salt, request.word);
  if (!expected || *expected != request.word_key) {
    result.stage = GateStage::word_key_mismatch;
    return result;
  }

  result.publish = registry.publish(game_id, request);
  if (!result.publish.ok()) {
    result.stage = GateStage::registry;
    result.registry_error = result.publish.error;
  }
  return result;
}

}  // namespace poko::publishing
