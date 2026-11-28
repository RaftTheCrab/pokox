#pragma once

#include "poko/foundation/cbor.hpp"
#include "poko/foundation/fixed_vec.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace poko::scene {

// Spec 27 "Engine scene": a scene is a named graph of entities serialized as
// canonical CBOR in `.pkx`. This module owns the document and its bytes; the
// runtime builds ECS archetypes, world transforms and asset handles from it.
//
// Wire shape (all keys required unless marked optional):
//   { "schemaWord": "WobblyMango",          // text, see MigrationRegistry
//     "root": <uint entity id>,             // must name an entity
//     "entities": [                         // <= kMaxEntities, stored by id
//       { "id": <uint != 0>,                // required
//         "name": <text>,                   // optional, defaults to ""
//         "parent": <uint entity id>,       // optional, must name an entity
//         "tags": [<text>, ...],            // optional, <= kMaxTags, unique
//         "layer": <uint 0..kMaxLayer>,     // optional, defaults to 0
//         "components": {                   // optional, <= kMaxComponents keys
//           "transform": { "translation": [x, y, z],
//                          "rotation": [yaw, pitch, roll],   // radians
//                          "scale": [x, y, z] },
//           "mesh": <text asset key>,
//           "rule": <text Mute module> },   // the rule the entity runs
//         "prefabCid": <text>,              // optional, opaque until ENG-90
//         "overrides": {...} } ] }          // optional, opaque CBOR map
//
// Numbers are engine units: an integer means whole units, a real is rounded
// half away from zero into Q16.16 and saturates, so the loaded document is
// bit-identical on every platform (spec 21). Saving writes Q16.16 exactly, so
// a load/save round-trip preserves the document. Unknown keys are skipped with
// a warning; a missing or wrongly typed known key fails the load, because
// engine data never guesses. Entities are kept sorted by id in both directions
// (spec 27 "Determinism boundary").
inline constexpr std::string_view kSchemaWord = "WobblyMango";

inline constexpr std::size_t kMaxSceneBytes = 16u * 1024u * 1024u;  // spec 27 "Limits"
inline constexpr std::size_t kMaxEntities = 16384;
inline constexpr std::size_t kMaxComponents = 32;
inline constexpr std::size_t kMaxTags = 8;
inline constexpr std::uint8_t kMaxLayer = 63;  // 64 layers
// A migration chain longer than this is a registry bug, not a document one.
inline constexpr std::size_t kMaxMigrationHops = 8;

// Local transform. Rotation is Euler radians applied yaw, then pitch, then
// roll; a quaternion type replaces it when the first consumer needs one.
struct Transform {
  math::FixedVec3 translation{};
  math::FixedVec3 rotation{};
  math::FixedVec3 scale = math::FixedVec3::one();

  bool operator==(const Transform&) const = default;
};

struct Entity {
  std::uint32_t id = 0;  // 1.., unique; 0 is reserved for "no entity"
  std::string name;
  std::optional<std::uint32_t> parent;
  std::vector<std::string> tags;
  std::uint8_t layer = 0;
  std::optional<Transform> transform;
  std::optional<std::string> mesh;
  std::optional<std::string> rule;
  // Prefab instance data. Kept as decoded CBOR until prefab graphs (ENG-90)
  // define typed properties; save re-emits it canonically, so editing a scene
  // never drops an instance override.
  std::optional<std::string> prefab_cid;
  std::optional<cbor::Value> overrides;
};

struct Document {
  std::uint32_t root = 0;
  std::vector<Entity> entities;  // ascending id, as loaded and as saved
};

// One skipped unknown key, located for the editor's problems panel. `where`
// uses the file's own order ("entities[3].components"), not the sorted document
// order, so it points at what the author wrote.
struct Warning {
  std::string where;  // "" for the top level, else "entities[3].components"
  std::string key;
};

enum class Errc : std::uint8_t {
  file_missing = 1,
  file_too_large,
  decode_failed,
  schema_word_missing,
  schema_word_unsupported,
  migration_failed,  // a registered migration did not produce its target word
  migration_loop,    // chain longer than kMaxMigrationHops
  missing_field,
  invalid_field,
  duplicate_id,
  root_missing,
  unknown_parent,
  cycle,
  too_many_entities,
  too_many_components,
  too_many_tags,
  duplicate_tag,
  invalid_layer,
};

[[nodiscard]] std::error_code make_error_code(Errc value) noexcept;

// One schema-word step. `apply` rewrites the decoded tree in place, including
// setting "schemaWord" to `to`. It runs inside load(), so it must not throw and
// must stay allocation-light: a migration that cannot complete reports failure
// by leaving the word unchanged, which load() turns into migration_failed.
struct Migration {
  std::string_view from;
  std::string_view to;
  void (*apply)(cbor::Value& root);
};

class MigrationRegistry {
 public:
  void add(Migration migration);
  [[nodiscard]] const Migration* find(std::string_view word) const noexcept;

 private:
  std::vector<Migration> migrations_;
};

// The words this build can upgrade. Empty while WobblyMango is the only word;
// the next schema change ships its migration here (spec 27: the word registry,
// not a numeric version, is the source of truth).
[[nodiscard]] const MigrationRegistry& builtin_migrations();

struct Loaded {
  Document document;
  std::error_code error;  // empty on success
  std::string detail;     // human-readable location of the failure
  std::vector<Warning> warnings;
};

struct Saved {
  std::vector<std::uint8_t> bytes;  // canonical CBOR, empty on failure
  std::error_code error;
  std::string detail;
};

[[nodiscard]] Loaded load(std::string_view bytes,
                          const MigrationRegistry& registry = builtin_migrations());
[[nodiscard]] Loaded load_file(const std::filesystem::path& path,
                               const MigrationRegistry& registry = builtin_migrations());

// Writes the document, validating every invariant load() enforces (ids, parents,
// cycles, root, limits) and sorting entities by id. Deterministic: equal
// documents give equal bytes.
[[nodiscard]] Saved save(const Document& document);

// Parent-before-child order, lowest ready id first (spec 27 "Transform
// hierarchy": local transforms reach world space in this order). Empty when the
// document has a cycle or an unresolvable parent, which load() and save() reject.
[[nodiscard]] std::vector<std::uint32_t> parent_before_child_order(const Document& document);

}  // namespace poko::scene

namespace std {
template <>
struct is_error_code_enum<poko::scene::Errc> : true_type {};
}  // namespace std
