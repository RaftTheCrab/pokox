#pragma once

#include "poko/scene/c_abi.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace poko::shell {

// INT-01: RAII client startup host over SCENE-CABI (poko/scene/c_abi.h).
// Loads a `.pkx` scene file, builds a `PokoSceneWorld` against an owned
// `PokoSceneAssets` table, and queues/flushes deferred structural changes at
// tick boundaries.
class SceneStartupSession {
 public:
  SceneStartupSession() = default;
  ~SceneStartupSession();

  SceneStartupSession(const SceneStartupSession&) = delete;
  SceneStartupSession& operator=(const SceneStartupSession&) = delete;
  SceneStartupSession(SceneStartupSession&& other) noexcept;
  SceneStartupSession& operator=(SceneStartupSession&& other) noexcept;

  // Loads `pkx_path` through `poko_scene_doc_load_file` and builds the initial
  // `PokoSceneWorld`. On failure returns false and populates `out_status`.
  [[nodiscard]] bool start_from_file(const char* pkx_path,
                                     PokoSceneStatus* out_status = nullptr);

  // D3 (OD-4 P5): the bytes twin — parses an already fetched and hash-verified
  // `.pkx` document from memory (the published-scene delivery path) and builds
  // the same initial world. On failure returns false and populates
  // `out_status`; on success the session owns its copy of the bytes.
  [[nodiscard]] bool start_from_bytes(const std::uint8_t* bytes,
                                      std::size_t length,
                                      PokoSceneStatus* out_status = nullptr);

  // Queues a deferred spawn for the next `tick_flush()` boundary.
  [[nodiscard]] bool queue_spawn(std::uint32_t id,
                                 const char* name,
                                 const char* const* tags = nullptr,
                                 std::size_t tag_count = 0);

  // Queues a deferred despawn for the next `tick_flush()` boundary.
  [[nodiscard]] bool queue_despawn(std::uint32_t id);

  // Flushes queued structural changes at the tick boundary, swapping in the
  // newly built `PokoSceneWorld` and freeing the previous one.
  [[nodiscard]] bool tick_flush(std::size_t* out_applied = nullptr,
                                std::size_t* out_rejected = nullptr,
                                PokoSceneStatus* out_status = nullptr);

  [[nodiscard]] std::size_t entity_count() const noexcept;
  [[nodiscard]] std::size_t live_assets() const noexcept;
  [[nodiscard]] std::size_t pending_commands() const noexcept;
  [[nodiscard]] bool read_entity(std::size_t index,
                                 PokoSceneEntity* out) const noexcept;
  [[nodiscard]] std::size_t index_of(std::uint32_t id) const noexcept;

  void reset() noexcept;

 private:
  // Shared tail of both start_from_* paths: assets, commands and the initial
  // world build. The doc must already be loaded (or null on failure).
  bool finish_start(PokoSceneStatus* out_status);

  PokoSceneDoc* doc_ = nullptr;
  PokoSceneAssets* assets_ = nullptr;
  PokoSceneWorld* world_ = nullptr;
  PokoSceneCommands* commands_ = nullptr;
};

}  // namespace poko::shell
