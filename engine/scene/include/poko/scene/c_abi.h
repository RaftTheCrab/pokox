// C ABI over poko::scene, for hosts that cannot link C++ themselves.
//
// The Windows shell is Rust and reaches the engine only through bridge/c_abi, so
// "load the scene at startup" needs a surface with no std::string, std::span or
// std::error_code crossing it. Everything here is C99, opaque pointers plus
// fixed-size structs, and no C++ exception may escape: each entry point catches
// and reports through PokoSceneStatus.
//
// Ownership:
//   - A PokoSceneDoc owns the parsed document. A PokoSceneWorld borrows it: the
//     doc must outlive every world built from it, and commands flushed into it
//     edit it in place.
//   - A PokoSceneAssets owns its references; a world built against it takes one
//     reference per mesh entity and gives it back when freed, so free the world
//     before the assets.
//   - Anything returned by a *_create or *_build is freed by its matching *_free
//     and by nothing else.

#ifndef POKO_SCENE_C_ABI_H
#define POKO_SCENE_C_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define POKO_SCENE_ABI_VERSION 1u

// Every call that can fail fills this instead of throwing or aborting.
typedef enum PokoSceneCode {
  POKO_SCENE_OK = 0,
  POKO_SCENE_ERR_ARGUMENT = 1,  // null pointer, bad index, oversized name
  POKO_SCENE_ERR_IO = 2,        // file could not be read
  POKO_SCENE_ERR_FORMAT = 3,    // not a valid .pkx / failed validation
  POKO_SCENE_ERR_WORLD = 4,     // document is unbuildable (cycle, bad parent)
  POKO_SCENE_ERR_INTERNAL = 5   // allocation failure or a caught C++ exception
} PokoSceneCode;

typedef struct PokoSceneStatus {
  PokoSceneCode code;
  char message[160];  // NUL-terminated, empty on success
} PokoSceneStatus;

// One entity as the shell needs it: identity, hierarchy, Q16.16 placement and
// the mesh handle. Handles are (generation << 16) | (slot + 1), matching
// AssetHandle; both fields are 0 when the entity has no mesh.
typedef struct PokoSceneEntity {
  uint32_t id;
  uint32_t parent;        // 0 = rooted
  uint32_t components;    // bitmask of poko::scene::Component
  uint32_t mesh_slot;     // slot + 1 decoded, 0 when no mesh
  uint32_t mesh_generation;
  int32_t translation[3];  // Q16.16
  int32_t rotation[9];     // row-major 3x3, Q16.16
  int32_t scale[3];        // Q16.16
} PokoSceneEntity;

typedef struct PokoSceneDoc PokoSceneDoc;
typedef struct PokoSceneAssets PokoSceneAssets;
typedef struct PokoSceneWorld PokoSceneWorld;
typedef struct PokoSceneCommands PokoSceneCommands;

uint32_t poko_scene_abi_version(void);

// --- documents --------------------------------------------------------------

// Parses `bytes` as a .pkx document. On failure returns NULL and fills `status`.
PokoSceneDoc* poko_scene_doc_load(const uint8_t* bytes, size_t length,
                                  PokoSceneStatus* status);

// Reads and parses `path`. UTF-8 path, must not be NULL.
PokoSceneDoc* poko_scene_doc_load_file(const char* path, PokoSceneStatus* status);

void poko_scene_doc_free(PokoSceneDoc* doc);

size_t poko_scene_doc_entity_count(const PokoSceneDoc* doc);
uint32_t poko_scene_doc_root(const PokoSceneDoc* doc);

// --- assets -----------------------------------------------------------------

PokoSceneAssets* poko_scene_assets_create(void);
void poko_scene_assets_free(PokoSceneAssets* assets);
size_t poko_scene_assets_live(const PokoSceneAssets* assets);

// --- worlds -----------------------------------------------------------------

// Builds archetypes and world transforms, acquiring one asset reference per mesh
// entity. Returns NULL with `status` set when the document cannot be built.
PokoSceneWorld* poko_scene_world_build(const PokoSceneDoc* doc,
                                       PokoSceneAssets* assets,
                                       PokoSceneStatus* status);
void poko_scene_world_free(PokoSceneWorld* world);

size_t poko_scene_world_entity_count(const PokoSceneWorld* world);

// Fills `out` for dense index `index` (parent-before-child order). Returns 1 on
// success, 0 when `index` is out of range or an argument is NULL.
int poko_scene_world_entity(const PokoSceneWorld* world, size_t index,
                            PokoSceneEntity* out);

// Dense index of `id`, or SIZE_MAX when absent.
size_t poko_scene_world_index_of(const PokoSceneWorld* world, uint32_t id);

// --- deferred structural changes --------------------------------------------

PokoSceneCommands* poko_scene_commands_create(void);
void poko_scene_commands_free(PokoSceneCommands* commands);
size_t poko_scene_commands_size(const PokoSceneCommands* commands);

// Queues a spawn. `tags` may be NULL when `tag_count` is 0; each tag is a
// NUL-terminated UTF-8 string. Returns 1 when queued, 0 when rejected.
int poko_scene_commands_spawn(PokoSceneCommands* commands, uint32_t id,
                              const char* name, const char* const* tags,
                              size_t tag_count);
int poko_scene_commands_despawn(PokoSceneCommands* commands, uint32_t id);

// Applies the queue to `doc` in submission order, rebuilds the world once and
// clears the queue. The previous world (if any) belongs to the caller and is not
// freed here: free it before overwriting the handle. Returns NULL and fills
// `status` when the rebuild fails; `applied` and `rejected` are always written.
// applies, `doc` keeps those edits and the caller still holds its previous
// world; nothing is rolled back. A host that cannot tolerate a half-applied tick
// keeps its own copy of the document bytes and reloads them.
PokoSceneWorld* poko_scene_commands_flush(PokoSceneCommands* commands,
                                          PokoSceneDoc* doc,
                                          PokoSceneAssets* assets,
                                          size_t* applied, size_t* rejected,
                                          PokoSceneStatus* status);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // POKO_SCENE_C_ABI_H
