// The C ABI is what the Rust shell will hold, so every entry point is exercised
// the way the shell uses it: bytes in, opaque handles, fixed structs out, and
// errors reported through PokoSceneStatus instead of an exception.
#include "poko/scene/c_abi.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "poko/scene/scene.hpp"

namespace {

int failures = 0;

#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

std::string status_text(const PokoSceneStatus& status) { return status.message; }

}  // namespace

int main() {
  CHECK(poko_scene_abi_version() == POKO_SCENE_ABI_VERSION);

  // A document the engine itself writes, so the bytes are canonical .pkx.
  poko::scene::Document document;
  poko::scene::Entity arena;
  arena.id = 1;
  arena.name = "arena";
  arena.tags = {"room"};
  poko::scene::Entity prop;
  prop.id = 2;
  prop.name = "prop";
  prop.parent = 1;
  prop.tags = {"prop"};
  prop.mesh = std::string("meshes/prop.pkmesh");
  document.entities = {arena, prop};
  document.root = 1;

  const poko::scene::Saved saved = poko::scene::save(document);
  CHECK(!saved.error);
  CHECK(!saved.bytes.empty());
  if (saved.error || saved.bytes.empty()) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  PokoSceneStatus status{};
  PokoSceneDoc* doc = poko_scene_doc_load(saved.bytes.data(), saved.bytes.size(), &status);
  CHECK(doc != nullptr);
  CHECK(status.code == POKO_SCENE_OK);
  CHECK(poko_scene_doc_entity_count(doc) == 2);
  CHECK(poko_scene_doc_root(doc) == 1);

  PokoSceneAssets* assets = poko_scene_assets_create();
  CHECK(assets != nullptr);

  PokoSceneWorld* world = poko_scene_world_build(doc, assets, &status);
  CHECK(world != nullptr);
  CHECK(status.code == POKO_SCENE_OK);
  CHECK(poko_scene_world_entity_count(world) == 2);
  CHECK(poko_scene_assets_live(assets) == 1);  // one mesh, one reference

  // Parent-before-child order: the arena is 1, the prop 2.
  PokoSceneEntity row{};
  CHECK(poko_scene_world_entity(world, 0, &row) == 1);
  CHECK(row.id == 1);
  CHECK(row.parent == 0);
  CHECK(row.mesh_slot == 0);
  CHECK(poko_scene_world_entity(world, 1, &row) == 1);
  CHECK(row.id == 2);
  CHECK(row.parent == 1);
  CHECK(row.mesh_slot != 0);
  CHECK(row.scale[0] != 0);  // Q16.16 one, borrowed through the ABI

  // Command buffer: spawn a tagged entity, flush once, get a new world.
  size_t applied = 0;
  size_t rejected = 0;
  PokoSceneCommands* commands = poko_scene_commands_create();
  const char* tags[] = {"spark"};
  CHECK(poko_scene_commands_spawn(commands, 3, "spark", tags, 1) == 1);
  CHECK(poko_scene_commands_spawn(commands, 3, "duplicate", nullptr, 0) == 1);
  CHECK(poko_scene_commands_size(commands) == 2);
  PokoSceneWorld* rebuilt =
      poko_scene_commands_flush(commands, doc, assets, &applied, &rejected, &status);
  CHECK(rebuilt != nullptr);
  CHECK(applied == 1);
  CHECK(rejected == 1);  // the duplicate id
  CHECK(poko_scene_commands_size(commands) == 0);
  CHECK(poko_scene_world_entity_count(rebuilt) == 3);
  CHECK(poko_scene_doc_entity_count(doc) == 3);  // flush edited the document

  // Argument and format failures are codes, not crashes.
  CHECK(poko_scene_world_entity(world, 99, &row) == 0);
  CHECK(poko_scene_doc_load(nullptr, 0, &status) == nullptr);
  CHECK(status.code == POKO_SCENE_ERR_ARGUMENT);
  const std::uint8_t rubbish[] = {0xff, 0x00, 0x12};
  CHECK(poko_scene_doc_load(rubbish, sizeof(rubbish), &status) == nullptr);
  CHECK(status.code == POKO_SCENE_ERR_FORMAT);
  CHECK(!status_text(status).empty());
  // A missing file is an I/O failure, not a malformed document.
  CHECK(poko_scene_doc_load_file("no_such_scene_000.pkx", &status) == nullptr);
  CHECK(status.code == POKO_SCENE_ERR_IO);
  CHECK(poko_scene_world_build(nullptr, assets, &status) == nullptr);
  CHECK(status.code == POKO_SCENE_ERR_ARGUMENT);
  CHECK(poko_scene_commands_spawn(commands, 0, "zero", nullptr, 0) == 0);

  // Document is still valid after a failed rebuild against a null doc.
  CHECK(poko_scene_commands_flush(commands, nullptr, assets, &applied, &rejected,
                                  &status) == nullptr);
  CHECK(status.code == POKO_SCENE_ERR_ARGUMENT);

  // Free order the shell must use: worlds first, then the assets and the doc.
  // Every world first: ~World gives its mesh references back to the asset
  // table, so freeing the assets while any world is alive is a use-after-free.
  poko_scene_world_free(rebuilt);
  poko_scene_world_free(world);
  poko_scene_commands_free(commands);
  poko_scene_assets_free(assets);  // a live world would have been a bug above
  poko_scene_doc_free(doc);
  poko_scene_doc_free(nullptr);  // harmless

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("SCENE_C_ABI_OK\n");
  return 0;
}
