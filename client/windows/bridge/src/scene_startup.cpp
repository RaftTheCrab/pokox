#include "poko/shell/scene_startup.hpp"

#include <utility>

namespace poko::shell {

SceneStartupSession::~SceneStartupSession() {
  reset();
}

SceneStartupSession::SceneStartupSession(SceneStartupSession&& other) noexcept
    : doc_(std::exchange(other.doc_, nullptr)),
      assets_(std::exchange(other.assets_, nullptr)),
      world_(std::exchange(other.world_, nullptr)),
      commands_(std::exchange(other.commands_, nullptr)) {}

SceneStartupSession& SceneStartupSession::operator=(
    SceneStartupSession&& other) noexcept {
  if (this != &other) {
    reset();
    doc_ = std::exchange(other.doc_, nullptr);
    assets_ = std::exchange(other.assets_, nullptr);
    world_ = std::exchange(other.world_, nullptr);
    commands_ = std::exchange(other.commands_, nullptr);
  }
  return *this;
}

void SceneStartupSession::reset() noexcept {
  // Ownership contract (c_abi.h): free world before assets, commands and doc.
  if (world_ != nullptr) {
    poko_scene_world_free(world_);
    world_ = nullptr;
  }
  if (commands_ != nullptr) {
    poko_scene_commands_free(commands_);
    commands_ = nullptr;
  }
  if (assets_ != nullptr) {
    poko_scene_assets_free(assets_);
    assets_ = nullptr;
  }
  if (doc_ != nullptr) {
    poko_scene_doc_free(doc_);
    doc_ = nullptr;
  }
}

bool SceneStartupSession::start_from_file(const char* pkx_path,
                                          PokoSceneStatus* out_status) {
  reset();
  if (poko_scene_abi_version() != POKO_SCENE_ABI_VERSION) {
    if (out_status != nullptr) {
      out_status->code = POKO_SCENE_ERR_INTERNAL;
    }
    return false;
  }

  doc_ = poko_scene_doc_load_file(pkx_path, out_status);
  return finish_start(out_status);
}

bool SceneStartupSession::start_from_bytes(const std::uint8_t* bytes,
                                           std::size_t length,
                                           PokoSceneStatus* out_status) {
  reset();
  if (poko_scene_abi_version() != POKO_SCENE_ABI_VERSION) {
    if (out_status != nullptr) {
      out_status->code = POKO_SCENE_ERR_INTERNAL;
    }
    return false;
  }

  doc_ = poko_scene_doc_load(bytes, length, out_status);
  return finish_start(out_status);
}

bool SceneStartupSession::finish_start(PokoSceneStatus* out_status) {
  if (doc_ == nullptr) {
    reset();
    return false;
  }

  assets_ = poko_scene_assets_create();
  commands_ = poko_scene_commands_create();
  if (assets_ == nullptr || commands_ == nullptr) {
    if (out_status != nullptr) {
      out_status->code = POKO_SCENE_ERR_INTERNAL;
    }
    reset();
    return false;
  }

  world_ = poko_scene_world_build(doc_, assets_, out_status);
  if (world_ == nullptr) {
    reset();
    return false;
  }
  return true;
}

bool SceneStartupSession::queue_spawn(std::uint32_t id,
                                      const char* name,
                                      const char* const* tags,
                                      std::size_t tag_count) {
  if (commands_ == nullptr) return false;
  return poko_scene_commands_spawn(commands_, id, name, tags, tag_count) != 0;
}

bool SceneStartupSession::queue_despawn(std::uint32_t id) {
  if (commands_ == nullptr) return false;
  return poko_scene_commands_despawn(commands_, id) != 0;
}

bool SceneStartupSession::tick_flush(std::size_t* out_applied,
                                     std::size_t* out_rejected,
                                     PokoSceneStatus* out_status) {
  if (commands_ == nullptr || doc_ == nullptr || assets_ == nullptr) {
    return false;
  }
  PokoSceneWorld* next_world = poko_scene_commands_flush(
      commands_, doc_, assets_, out_applied, out_rejected, out_status);
  if (next_world == nullptr) {
    return false;
  }
  if (world_ != nullptr) {
    poko_scene_world_free(world_);
  }
  world_ = next_world;
  return true;
}

std::size_t SceneStartupSession::entity_count() const noexcept {
  return poko_scene_world_entity_count(world_);
}

std::size_t SceneStartupSession::live_assets() const noexcept {
  return poko_scene_assets_live(assets_);
}

std::size_t SceneStartupSession::pending_commands() const noexcept {
  return poko_scene_commands_size(commands_);
}

bool SceneStartupSession::read_entity(std::size_t index,
                                      PokoSceneEntity* out) const noexcept {
  return poko_scene_world_entity(world_, index, out) != 0;
}

std::size_t SceneStartupSession::index_of(std::uint32_t id) const noexcept {
  return poko_scene_world_index_of(world_, id);
}

}  // namespace poko::shell
