#pragma once

#include "poko/foundation/cbor.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::cbor {

// ENG-36: CBOR schema versioning for engine data (spec 21 "Serialization").
// Every serialized engine data document carries a `"schemaWord"` text key.
// Loading an older word runs registered migrations up to `target_word`; an
// unmigrated word fails explicitly. Unknown keys are skipped with warnings;
// missing required keys fail.
inline constexpr std::size_t kMaxSchemaMigrationHops = 8;

enum class SchemaErrc : std::uint8_t {
  ok = 0,
  decode_failed,
  root_not_map,
  missing_schema_word,
  invalid_schema_word,
  unmigrated_schema,
  migration_failed,
  migration_loop,
  missing_required_field,
  encode_failed,
};

struct SchemaError {
  SchemaErrc code = SchemaErrc::ok;
  std::string detail;

  [[nodiscard]] explicit operator bool() const noexcept {
    return code != SchemaErrc::ok;
  }
};

struct SchemaMigration {
  std::string from;
  std::string to;
  bool (*apply)(Value& root) = nullptr;
};

struct SchemaSpec {
  std::string target_word;
  std::vector<std::string> required_keys;
  std::vector<std::string> known_keys;
  std::vector<SchemaMigration> migrations;
};

struct VersionedLoadResult {
  Value root;
  std::vector<std::string> warnings;  // skipped unknown top-level keys
  std::size_t migrations_applied = 0;
  SchemaError error;
};

struct VersionedSaveResult {
  std::vector<std::uint8_t> bytes;
  SchemaError error;
};

// Decodes CBOR bytes, enforces `"schemaWord"` and migrations, checks required
// keys, and records warnings for unknown keys.
[[nodiscard]] VersionedLoadResult load_versioned_cbor(std::string_view bytes,
                                                      const SchemaSpec& spec);

// Sets `"schemaWord"` to `schema_word` on a map Value and encodes canonically.
[[nodiscard]] VersionedSaveResult save_versioned_cbor(
    Value root,
    std::string_view schema_word);

}  // namespace poko::cbor
