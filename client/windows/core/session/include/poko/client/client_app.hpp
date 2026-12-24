#pragma once

#include "poko/client/auth_session.hpp"
#include "poko/client/catalog_cache.hpp"
#include "poko/client/chunk_cache.hpp"
#include "poko/client/launch_gate.hpp"
#include "poko/client/offline_mode.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client {

enum class ConnectionStatus : std::uint8_t {
  offline = 0,
  connecting = 1,
  connected = 2,
  degraded = 3,
};

struct ClientLaunchDecision {
  bool allowed = false;
  bool offline_mode = false;
  std::string game_id;
  std::string word_key;
  std::string reason;
};

struct ClientGameSummary {
  std::string game_id;
  std::string title;
  std::string live_word;
  std::string live_word_key;
  bool installed = false;
  bool needs_client_update = false;
};

// Unified client core coordinator tying AuthSession, CatalogCache, ChunkCache,
// OfflineMode, and LaunchGate together for the Windows & Android shells.
class ClientApp {
 public:
  explicit ClientApp(std::uint32_t client_build = 1,
                     std::uint64_t cache_budget_bytes = 8ull * 1024ull * 1024ull * 1024ull);

  AuthSession& auth() noexcept { return auth_; }
  const AuthSession& auth() const noexcept { return auth_; }

  CatalogCache& catalog() noexcept { return catalog_; }
  const CatalogCache& catalog() const noexcept { return catalog_; }

  ChunkCache& chunks() noexcept { return chunks_; }
  const ChunkCache& chunks() const noexcept { return chunks_; }

  void set_connection(ConnectionStatus status) noexcept { conn_ = status; }
  [[nodiscard]] ConnectionStatus connection() const noexcept { return conn_; }

  void register_game_title(std::string_view game_id, std::string_view title);
  [[nodiscard]] CatalogError apply_catalog(const CatalogSnapshot& snapshot);
  [[nodiscard]] bool cache_chunk(std::string_view cid,
                                 std::uint64_t size_bytes,
                                 bool pin = false);

  [[nodiscard]] std::vector<ClientGameSummary> library_games() const;

  // Decides whether `game_id` can launch right now (online or offline cached).
  [[nodiscard]] ClientLaunchDecision can_launch(std::string_view game_id,
                                                std::uint64_t now_epoch_s) const;

 private:
  std::uint32_t client_build_ = 1;
  AuthSession auth_{};
  CatalogCache catalog_;
  ChunkCache chunks_;
  ConnectionStatus conn_ = ConnectionStatus::offline;
  std::vector<std::pair<std::string, std::string>> titles_;
};

}  // namespace poko::client
