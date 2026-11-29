#include "poko/scene/c_abi.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "poko/scene/runtime.hpp"
#include "poko/scene/scene.hpp"

struct PokoSceneDoc {
  poko::scene::Document document;
};

struct PokoSceneAssets {
  poko::scene::AssetTable table;
};

struct PokoSceneWorld {
  poko::scene::World world;
};

struct PokoSceneCommands {
  poko::scene::CommandBuffer buffer;
};

namespace {

// Copies `text` into the fixed status buffer, never truncating mid-character in
// a way that leaves invalid UTF-8: a byte boundary is fine for diagnostics.
void set_status(PokoSceneStatus* status, PokoSceneCode code, const char* text) {
  if (status == nullptr) return;
  status->code = code;
  const std::size_t limit = sizeof(status->message) - 1;
  std::size_t n = text == nullptr ? 0 : std::strlen(text);
  if (n > limit) n = limit;
  if (n != 0) std::memcpy(status->message, text, n);
  status->message[n] = '\0';
}

void clear_status(PokoSceneStatus* status) { set_status(status, POKO_SCENE_OK, ""); }

void set_status_from_error(PokoSceneStatus* status, PokoSceneCode code,
                           const std::error_code& error, const std::string& detail) {
  std::string text = error.message();
  if (!detail.empty()) {
    text += ": ";
    text += detail;
  }
  set_status(status, code, text.c_str());
}

int32_t to_raw(poko::math::Fixed value) { return value.raw(); }

}  // namespace

extern "C" {

uint32_t poko_scene_abi_version(void) { return POKO_SCENE_ABI_VERSION; }

PokoSceneDoc* poko_scene_doc_load(const uint8_t* bytes, size_t length,
                                  PokoSceneStatus* status) {
  if (bytes == nullptr || length == 0) {
    set_status(status, POKO_SCENE_ERR_ARGUMENT, "empty document bytes");
    return nullptr;
  }
  try {
    const auto view = std::string_view(reinterpret_cast<const char*>(bytes), length);
    poko::scene::Loaded loaded = poko::scene::load(view);
    if (loaded.error) {
      set_status_from_error(status, POKO_SCENE_ERR_FORMAT, loaded.error, loaded.detail);
      return nullptr;
    }
    auto* doc = new PokoSceneDoc{std::move(loaded.document)};
    clear_status(status);
    return doc;
  } catch (const std::exception& e) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, e.what());
    return nullptr;
  } catch (...) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, "unknown exception in doc load");
    return nullptr;
  }
}

PokoSceneDoc* poko_scene_doc_load_file(const char* path, PokoSceneStatus* status) {
  if (path == nullptr || path[0] == '\0') {
    set_status(status, POKO_SCENE_ERR_ARGUMENT, "null path");
    return nullptr;
  }
  try {
    poko::scene::Loaded loaded = poko::scene::load_file(path);
    if (loaded.error) {
      // Missing or unreadable files are I/O failures, not malformed documents;
      // document the real code rather than guessing from the message text.
      const bool io = loaded.error == poko::scene::Errc::file_missing ||
                      loaded.error == poko::scene::Errc::file_too_large;
      set_status_from_error(status, io ? POKO_SCENE_ERR_IO : POKO_SCENE_ERR_FORMAT,
                            loaded.error, loaded.detail);
      return nullptr;
    }
    auto* doc = new PokoSceneDoc{std::move(loaded.document)};
    clear_status(status);
    return doc;
  } catch (const std::exception& e) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, e.what());
    return nullptr;
  } catch (...) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, "unknown exception in load_file");
    return nullptr;
  }
}

void poko_scene_doc_free(PokoSceneDoc* doc) { delete doc; }

size_t poko_scene_doc_entity_count(const PokoSceneDoc* doc) {
  return doc == nullptr ? 0 : doc->document.entities.size();
}

uint32_t poko_scene_doc_root(const PokoSceneDoc* doc) {
  return doc == nullptr ? 0 : doc->document.root;
}

PokoSceneAssets* poko_scene_assets_create(void) { return new PokoSceneAssets{}; }

void poko_scene_assets_free(PokoSceneAssets* assets) { delete assets; }

size_t poko_scene_assets_live(const PokoSceneAssets* assets) {
  return assets == nullptr ? 0 : assets->table.live();
}

PokoSceneWorld* poko_scene_world_build(const PokoSceneDoc* doc,
                                       PokoSceneAssets* assets,
                                       PokoSceneStatus* status) {
  if (doc == nullptr || assets == nullptr) {
    set_status(status, POKO_SCENE_ERR_ARGUMENT, "null doc or assets");
    return nullptr;
  }
  try {
    poko::scene::BuiltWorld built = poko::scene::World::build(doc->document, assets->table);
    if (built.error) {
      set_status_from_error(status, POKO_SCENE_ERR_WORLD, built.error, built.detail);
      return nullptr;
    }
    auto* world = new PokoSceneWorld{std::move(built.world)};
    clear_status(status);
    return world;
  } catch (const std::exception& e) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, e.what());
    return nullptr;
  } catch (...) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, "unknown exception in world build");
    return nullptr;
  }
}

void poko_scene_world_free(PokoSceneWorld* world) { delete world; }

size_t poko_scene_world_entity_count(const PokoSceneWorld* world) {
  return world == nullptr ? 0 : world->world.entity_count();
}

int poko_scene_world_entity(const PokoSceneWorld* world, size_t index,
                            PokoSceneEntity* out) {
  if (world == nullptr || out == nullptr || index >= world->world.entity_count()) {
    return 0;
  }
  const poko::scene::EntityView& view = world->world.at(index);
  const poko::scene::WorldTransform& transform = world->world.world_transform(index);
  out->id = view.id;
  out->parent = view.parent;
  out->components = static_cast<uint32_t>(view.components);
  out->mesh_slot = view.mesh.valid() ? (view.mesh.value & 0xFFFFu) : 0u;
  out->mesh_generation = view.mesh.valid() ? (view.mesh.value >> 16) : 0u;
  for (int axis = 0; axis < 3; ++axis) {
    out->translation[axis] = to_raw(transform.translation[axis]);
    out->scale[axis] = to_raw(transform.scale[axis]);
  }
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      out->rotation[row * 3 + col] = to_raw(transform.rotation.m[row][col]);
    }
  }
  return 1;
}

size_t poko_scene_world_index_of(const PokoSceneWorld* world, uint32_t id) {
  return world == nullptr ? SIZE_MAX : world->world.index_of(id);
}

PokoSceneCommands* poko_scene_commands_create(void) { return new PokoSceneCommands{}; }

void poko_scene_commands_free(PokoSceneCommands* commands) { delete commands; }

size_t poko_scene_commands_size(const PokoSceneCommands* commands) {
  return commands == nullptr ? 0 : commands->buffer.size();
}

int poko_scene_commands_spawn(PokoSceneCommands* commands, uint32_t id,
                              const char* name, const char* const* tags,
                              size_t tag_count) {
  if (commands == nullptr || id == 0) return 0;
  if (tag_count != 0 && tags == nullptr) return 0;
  try {
    poko::scene::Entity entity;
    entity.id = id;
    if (name != nullptr) entity.name = name;
    entity.tags.reserve(tag_count);
    for (size_t i = 0; i < tag_count; ++i) {
      if (tags[i] == nullptr) return 0;
      entity.tags.emplace_back(tags[i]);
    }
    return commands->buffer.spawn(std::move(entity)) ? 1 : 0;
  } catch (...) {
    return 0;
  }
}

int poko_scene_commands_despawn(PokoSceneCommands* commands, uint32_t id) {
  if (commands == nullptr || id == 0) return 0;
  try {
    return commands->buffer.despawn(id) ? 1 : 0;
  } catch (...) {
    return 0;
  }
}

PokoSceneWorld* poko_scene_commands_flush(PokoSceneCommands* commands,
                                          PokoSceneDoc* doc,
                                          PokoSceneAssets* assets,
                                          size_t* applied, size_t* rejected,
                                          PokoSceneStatus* status) {
  if (applied != nullptr) *applied = 0;
  if (rejected != nullptr) *rejected = 0;
  if (commands == nullptr || doc == nullptr || assets == nullptr) {
    set_status(status, POKO_SCENE_ERR_ARGUMENT, "null commands, doc or assets");
    return nullptr;
  }
  try {
    poko::scene::CommandBuffer::Applied result =
        commands->buffer.flush(doc->document, assets->table);
    if (applied != nullptr) *applied = result.applied;
    if (rejected != nullptr) *rejected = result.rejected;
    if (result.error) {
      set_status_from_error(status, POKO_SCENE_ERR_WORLD, result.error, result.detail);
      return nullptr;
    }
    auto* world = new PokoSceneWorld{std::move(result.world)};
    clear_status(status);
    return world;
  } catch (const std::exception& e) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, e.what());
    return nullptr;
  } catch (...) {
    set_status(status, POKO_SCENE_ERR_INTERNAL, "unknown exception in flush");
    return nullptr;
  }
}

}  // extern "C"
