#include "poko/client/client_app.hpp"

namespace poko::client {

ClientApp::ClientApp(std::uint32_t client_build, std::uint64_t cache_budget_bytes)
    : client_build_(client_build), catalog_(client_build), chunks_(cache_budget_bytes) {}

void ClientApp::register_game_title(std::string_view game_id, std::string_view title) {
  for (auto& kv : titles_) {
    if (kv.first == game_id) {
      kv.second = std::string(title);
      return;
    }
  }
  titles_.emplace_back(std::string(game_id), std::string(title));
}

CatalogError ClientApp::apply_catalog(const CatalogSnapshot& snapshot) {
  return catalog_.apply(snapshot);
}

bool ClientApp::cache_chunk(std::string_view cid, std::uint64_t size_bytes, bool pin) {
  const auto err = chunks_.put(std::string(cid), size_bytes, pin);
  return err == CacheError::none;
}

std::vector<ClientGameSummary> ClientApp::library_games() const {
  std::vector<ClientGameSummary> out;
  for (const auto& [game_id, title] : titles_) {
    const auto live = catalog_.live(game_id);
    if (!live.has_value()) continue;

    bool all_cached = !live->chunk_cids.empty();
    for (const auto& cid : live->chunk_cids) {
      if (!chunks_.contains(cid)) {
        all_cached = false;
        break;
      }
    }

    ClientGameSummary item;
    item.game_id = game_id;
    item.title = title;
    item.live_word = live->word;
    item.live_word_key = live->word_key;
    item.installed = all_cached;
    item.needs_client_update = !catalog_.live_launchable(game_id);
    out.push_back(std::move(item));
  }
  return out;
}

ClientLaunchDecision ClientApp::can_launch(std::string_view game_id,
                                           std::uint64_t now_epoch_s) const {
  ClientLaunchDecision dec;
  dec.game_id = std::string(game_id);

  if (!auth_.is_signed_in()) {
    dec.reason = "sign in required";
    return dec;
  }

  const auto live = catalog_.live(game_id);
  if (!live.has_value()) {
    dec.reason = "game not found in catalog";
    return dec;
  }

  dec.word_key = live->word_key;
  if (!catalog_.live_launchable(game_id)) {
    dec.reason = "client update required";
    return dec;
  }

  bool all_cached = !live->chunk_cids.empty();
  for (const auto& cid : live->chunk_cids) {
    if (!chunks_.contains(cid)) {
      all_cached = false;
      break;
    }
  }
  if (!all_cached) {
    dec.reason = "game chunks not downloaded";
    return dec;
  }

  if (conn_ == ConnectionStatus::offline || auth_.is_guest()) {
    dec.allowed = true;
    dec.offline_mode = true;
    dec.reason = "offline cached single-player";
    return dec;
  }

  if (!auth_.can_play_online(now_epoch_s)) {
    dec.reason = "session expired; re-authenticate";
    return dec;
  }

  dec.allowed = true;
  dec.offline_mode = false;
  dec.reason = "ready for online launch";
  return dec;
}

}  // namespace poko::client
