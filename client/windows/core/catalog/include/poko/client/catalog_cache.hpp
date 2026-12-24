// CLI-03: catalog sync and manifest cache (spec 14 "Catalog and patcher").
// The catalog is the list of release manifests the account can access. A
// server snapshot replaces one game's version list wholesale and carries a
// generation; a snapshot older than the cached generation is refused so a
// replayed or reordered response never rolls the list back. Versions are
// sorted by registry position descending (newest first). The live pointer
// must name one of the game's own versions. A manifest whose minimum client
// version is above the running client is still listed but marked
// `needs_client_update` so the UI can say why it cannot launch.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client {

inline constexpr std::size_t kMaxVersionsPerGame = 64;
inline constexpr std::size_t kMaxLibraryGames = 500;  // spec 14 limit

struct ReleaseManifestRef {
  std::string word;           // public version name
  std::string word_key;       // 32 lowercase hex
  std::uint64_t position = 0; // registry position, monotonic per game
  std::uint8_t revision = 0;  // VER-15 hotfix byte
  std::uint32_t min_client = 0;  // minimum client build number
  std::vector<std::string> chunk_cids;  // for the patcher (CLI-04)
};

struct CatalogSnapshot {
  std::string game_id;
  std::uint64_t generation = 0;
  std::string live_word_key;  // the version pointer
  std::vector<ReleaseManifestRef> versions;
};

enum class CatalogError : std::uint8_t {
  none,
  empty_game_id,
  stale_generation,
  too_many_versions,
  too_many_games,
  duplicate_word_key,
  bad_word_key,
  live_not_in_list,
  unknown_game,
};

[[nodiscard]] inline const char* catalog_error_name(CatalogError error) {
  switch (error) {
    case CatalogError::none: return "none";
    case CatalogError::empty_game_id: return "empty_game_id";
    case CatalogError::stale_generation: return "stale_generation";
    case CatalogError::too_many_versions: return "too_many_versions";
    case CatalogError::too_many_games: return "too_many_games";
    case CatalogError::duplicate_word_key: return "duplicate_word_key";
    case CatalogError::bad_word_key: return "bad_word_key";
    case CatalogError::live_not_in_list: return "live_not_in_list";
    case CatalogError::unknown_game: return "unknown_game";
  }
  return "unknown";
}

namespace catalog_detail {
[[nodiscard]] inline bool is_word_key(std::string_view text) {
  if (text.size() != 32) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
}  // namespace catalog_detail

struct CatalogEntry {
  ReleaseManifestRef manifest;
  bool is_live = false;
  bool needs_client_update = false;
};

class CatalogCache {
 public:
  explicit CatalogCache(std::uint32_t client_build) : client_build_(client_build) {}

  // Applies a snapshot for one game. Validation is complete before any
  // write, so a refused snapshot leaves the cached list untouched.
  CatalogError apply(const CatalogSnapshot& snapshot) {
    if (snapshot.game_id.empty()) return CatalogError::empty_game_id;
    if (snapshot.versions.size() > kMaxVersionsPerGame) return CatalogError::too_many_versions;
    auto existing = games_.find(snapshot.game_id);
    if (existing == games_.end() && games_.size() >= kMaxLibraryGames) {
      return CatalogError::too_many_games;
    }
    if (existing != games_.end() && snapshot.generation <= existing->second.generation) {
      return CatalogError::stale_generation;
    }
    std::set<std::string> keys;
    bool live_found = snapshot.versions.empty() && snapshot.live_word_key.empty();
    for (const auto& v : snapshot.versions) {
      if (!catalog_detail::is_word_key(v.word_key)) return CatalogError::bad_word_key;
      if (!keys.insert(v.word_key).second) return CatalogError::duplicate_word_key;
      if (v.word_key == snapshot.live_word_key) live_found = true;
    }
    if (!live_found) return CatalogError::live_not_in_list;

    GameState state;
    state.generation = snapshot.generation;
    state.live_word_key = snapshot.live_word_key;
    state.versions = snapshot.versions;
    std::stable_sort(state.versions.begin(), state.versions.end(),
                     [](const ReleaseManifestRef& a, const ReleaseManifestRef& b) {
                       if (a.position != b.position) return a.position > b.position;
                       return a.revision > b.revision;
                     });
    games_[snapshot.game_id] = std::move(state);
    return CatalogError::none;
  }

  // The version list for a game, newest first, with live and update flags.
  [[nodiscard]] std::vector<CatalogEntry> versions(std::string_view game_id) const {
    std::vector<CatalogEntry> out;
    auto it = games_.find(std::string(game_id));
    if (it == games_.end()) return out;
    for (const auto& m : it->second.versions) {
      CatalogEntry e;
      e.manifest = m;
      e.is_live = (m.word_key == it->second.live_word_key);
      e.needs_client_update = (m.min_client > client_build_);
      out.push_back(std::move(e));
    }
    return out;
  }

  // The manifest the live pointer names, if the game is cached.
  [[nodiscard]] std::optional<ReleaseManifestRef> live(std::string_view game_id) const {
    auto it = games_.find(std::string(game_id));
    if (it == games_.end()) return std::nullopt;
    for (const auto& m : it->second.versions) {
      if (m.word_key == it->second.live_word_key) return m;
    }
    return std::nullopt;
  }

  // True when the live manifest can run on this client build.
  [[nodiscard]] bool live_launchable(std::string_view game_id) const {
    const auto m = live(game_id);
    return m.has_value() && m->min_client <= client_build_;
  }

  [[nodiscard]] std::optional<std::uint64_t> generation(std::string_view game_id) const {
    auto it = games_.find(std::string(game_id));
    if (it == games_.end()) return std::nullopt;
    return it->second.generation;
  }

  // Games the account is entitled to, in id order; games in the cache but
  // not in the entitlement list are hidden, never deleted.
  [[nodiscard]] std::vector<std::string> visible_games(const std::set<std::string>& entitled) const {
    std::vector<std::string> out;
    for (const auto& [id, _] : games_) {
      if (entitled.count(id)) out.push_back(id);
    }
    return out;
  }

  CatalogError forget(std::string_view game_id) {
    return games_.erase(std::string(game_id)) ? CatalogError::none : CatalogError::unknown_game;
  }

  [[nodiscard]] std::size_t game_count() const { return games_.size(); }
  [[nodiscard]] std::uint32_t client_build() const { return client_build_; }

 private:
  struct GameState {
    std::uint64_t generation = 0;
    std::string live_word_key;
    std::vector<ReleaseManifestRef> versions;  // newest first
  };

  std::uint32_t client_build_;
  std::map<std::string, GameState> games_;
};

}  // namespace poko::client
