#include "poko/foundation/cbor_schema.hpp"

#include <algorithm>
#include <utility>

namespace poko::cbor {
namespace {

SchemaError make_error(SchemaErrc code, std::string detail) {
  return SchemaError{code, std::move(detail)};
}

Member* find_member(Value& map, std::string_view key) noexcept {
  for (auto& m : map.entries) {
    if (m.first.type == Type::text && m.first.string.has_value() &&
        *m.first.string == key) {
      return &m;
    }
  }
  return nullptr;
}

const Member* find_member(const Value& map, std::string_view key) noexcept {
  for (const auto& m : map.entries) {
    if (m.first.type == Type::text && m.first.string.has_value() &&
        *m.first.string == key) {
      return &m;
    }
  }
  return nullptr;
}

bool contains_key(const std::vector<std::string>& list, std::string_view key) {
  return std::find(list.begin(), list.end(), key) != list.end();
}

const SchemaMigration* find_migration(const SchemaSpec& spec,
                                      std::string_view from_word) noexcept {
  for (const auto& m : spec.migrations) {
    if (m.from == from_word) return &m;
  }
  return nullptr;
}

}  // namespace

VersionedLoadResult load_versioned_cbor(std::string_view bytes,
                                          const SchemaSpec& spec) {
  VersionedLoadResult out;
  const Result decoded = decode(bytes);
  if (decoded.error != Error::none) {
    out.error = make_error(SchemaErrc::decode_failed, "cbor decode failed");
    return out;
  }
  if (decoded.value.type != Type::map) {
    out.error = make_error(SchemaErrc::root_not_map, "root value must be a map");
    return out;
  }

  out.root = decoded.value;

  for (std::size_t hop = 0;; ++hop) {
    const Member* sw = find_member(out.root, "schemaWord");
    if (!sw) {
      out.error = make_error(SchemaErrc::missing_schema_word,
                             "missing schemaWord");
      return out;
    }
    if (sw->second.type != Type::text || !sw->second.string.has_value()) {
      out.error = make_error(SchemaErrc::invalid_schema_word,
                             "schemaWord must be text");
      return out;
    }
    // Copied: mig->apply() rewrites (and may reallocate) out.root, which would
    // dangle a reference into the old map.
    const std::string word = *sw->second.string;
    if (word == spec.target_word) {
      break;
    }
    if (hop >= kMaxSchemaMigrationHops) {
      out.error = make_error(SchemaErrc::migration_loop,
                             "migration chain exceeded max hops");
      return out;
    }
    const SchemaMigration* mig = find_migration(spec, word);
    if (!mig) {
      out.error = make_error(SchemaErrc::unmigrated_schema,
                             "unmigrated schemaWord: " + word);
      return out;
    }
    if (!mig->apply || !mig->apply(out.root)) {
      out.error = make_error(SchemaErrc::migration_failed,
                             "migration failed from: " + word);
      return out;
    }
    const Member* after = find_member(out.root, "schemaWord");
    if (!after || after->second.type != Type::text ||
        !after->second.string.has_value() || *after->second.string != mig->to) {
      out.error = make_error(SchemaErrc::migration_failed,
                             "migration did not publish target word: " + mig->to);
      return out;
    }
    ++out.migrations_applied;
  }

  for (const auto& req : spec.required_keys) {
    if (!find_member(out.root, req)) {
      out.error = make_error(SchemaErrc::missing_required_field,
                             "missing required field: " + req);
      return out;
    }
  }

  for (const auto& m : out.root.entries) {
    if (m.first.type != Type::text || !m.first.string.has_value()) continue;
    const std::string_view key = *m.first.string;
    if (key == "schemaWord") continue;
    if (!contains_key(spec.required_keys, key) &&
        !contains_key(spec.known_keys, key)) {
      out.warnings.push_back(std::string(key));
    }
  }

  return out;
}

VersionedSaveResult save_versioned_cbor(Value root,
                                          std::string_view schema_word) {
  VersionedSaveResult out;
  if (root.type != Type::map) {
    out.error = make_error(SchemaErrc::root_not_map, "root value must be a map");
    return out;
  }
  if (schema_word.empty()) {
    out.error = make_error(SchemaErrc::invalid_schema_word,
                           "schemaWord cannot be empty");
    return out;
  }

  Value sw_val;
  sw_val.type = Type::text;
  sw_val.string = std::string(schema_word);

  if (Member* existing = find_member(root, "schemaWord")) {
    existing->second = std::move(sw_val);
  } else {
    Value key;
    key.type = Type::text;
    key.string = "schemaWord";
    root.entries.emplace_back(std::move(key), std::move(sw_val));
  }

  std::vector<std::uint8_t> buf;
  const Error enc_err = encode(root, buf);
  if (enc_err != Error::none) {
    out.error = make_error(SchemaErrc::encode_failed, "cbor encode failed");
    return out;
  }
  out.bytes = std::move(buf);
  return out;
}

}  // namespace poko::cbor
