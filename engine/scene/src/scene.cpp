#include "poko/scene/scene.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>
#include <utility>

namespace poko::scene {
namespace {

constexpr double kFixedScale = 65536.0;  // math::Fixed::kScale as a double

class SceneCategory : public std::error_category {
 public:
  const char* name() const noexcept override { return "poko.scene"; }
  std::string message(int value) const override {
    switch (static_cast<Errc>(value)) {
      case Errc::file_missing: return "scene file cannot be read";
      case Errc::file_too_large: return "scene exceeds the 16 MiB limit";
      case Errc::decode_failed: return "scene is not well-formed CBOR";
      case Errc::schema_word_missing: return "scene has no schemaWord";
      case Errc::schema_word_unsupported: return "schemaWord has no registered migration";
      case Errc::migration_failed: return "migration did not produce its target schemaWord";
      case Errc::migration_loop: return "migration chain is longer than kMaxMigrationHops";
      case Errc::missing_field: return "required field is missing";
      case Errc::invalid_field: return "field has the wrong type or value";
      case Errc::duplicate_id: return "two entities share an id";
      case Errc::root_missing: return "root does not name an entity";
      case Errc::unknown_parent: return "parent does not name an entity";
      case Errc::cycle: return "parent links form a cycle";
      case Errc::too_many_entities: return "scene has more than 16384 entities";
      case Errc::too_many_components: return "entity has more than 32 components";
      case Errc::too_many_tags: return "entity has more than 8 tags";
      case Errc::duplicate_tag: return "entity repeats a tag";
      case Errc::invalid_layer: return "layer is outside 0..63";
    }
    return "unknown scene error";
  }
};

// One parse or validation failure; `failed == false` means success.
struct Failure {
  bool failed = false;
  Errc code = Errc::invalid_field;
  std::string detail;
};

Failure failure(Errc code, std::string detail) { return {true, code, std::move(detail)}; }

Loaded load_failure(Errc code, std::string detail) {
  Loaded out;
  out.error = make_error_code(code);
  out.detail = std::move(detail);
  return out;
}

const cbor::Value* field(const cbor::Value& map, std::string_view key) noexcept {
  if (map.type != cbor::Type::map) return nullptr;
  for (const cbor::Member& entry : map.entries) {
    if (entry.first.type == cbor::Type::text && entry.first.string && *entry.first.string == key) {
      return &entry.second;
    }
  }
  return nullptr;
}

bool read_uint(const cbor::Value& value, std::uint64_t& out) noexcept {
  if (value.type != cbor::Type::uint) return false;
  out = value.u;
  return true;
}

bool read_text(const cbor::Value& value, std::string_view& out) noexcept {
  if (value.type != cbor::Type::text || !value.string) return false;
  out = *value.string;
  return true;
}

// Scene numbers are engine units rounded into Q16.16 half away from zero.
// Deterministic on every platform; out-of-range values saturate.
bool read_number(const cbor::Value& value, math::Fixed& out) noexcept {
  double units = 0.0;
  if (value.type == cbor::Type::uint) units = static_cast<double>(value.u);
  else if (value.type == cbor::Type::nint) units = static_cast<double>(value.i);
  else if (value.type == cbor::Type::real) {
    if (!std::isfinite(value.real)) return false;
    units = value.real;
  } else {
    return false;
  }
  const double scaled = units * kFixedScale;
  if (scaled >= 2147483647.0) {
    out = math::Fixed::from_raw(std::numeric_limits<std::int32_t>::max());
    return true;
  }
  if (scaled <= -2147483648.0) {
    out = math::Fixed::from_raw(std::numeric_limits<std::int32_t>::min());
    return true;
  }
  out = math::Fixed::from_raw(static_cast<std::int32_t>(std::llround(scaled)));
  return true;
}

bool read_vec3(const cbor::Value& value, math::FixedVec3& out) noexcept {
  if (value.type != cbor::Type::array || value.items.size() != 3) return false;
  math::Fixed component[3];
  for (std::size_t i = 0; i < 3; ++i) {
    if (!read_number(value.items[i], component[i])) return false;
  }
  out = math::FixedVec3{component[0], component[1], component[2]};
  return true;
}

bool read_transform(const cbor::Value& value, Transform& out, std::vector<Warning>& warnings,
                    const std::string& where) {
  if (value.type != cbor::Type::map) return false;
  out = Transform{};
  for (const cbor::Member& entry : value.entries) {
    std::string_view key;
    if (!read_text(entry.first, key)) return false;
    if (key == "translation") {
      if (!read_vec3(entry.second, out.translation)) return false;
    } else if (key == "rotation") {
      if (!read_vec3(entry.second, out.rotation)) return false;
    } else if (key == "scale") {
      if (!read_vec3(entry.second, out.scale)) return false;
    } else {
      warnings.push_back({where, std::string(key)});
    }
  }
  return true;
}

Failure parse_entity(const cbor::Value& value, std::size_t index, Entity& entity,
                     std::vector<Warning>& warnings) {
  const std::string where = "entities[" + std::to_string(index) + "]";
  if (value.type != cbor::Type::map) return failure(Errc::invalid_field, where + ": expected a map");

  const cbor::Value* id = field(value, "id");
  if (!id) return failure(Errc::missing_field, where + ".id");
  std::uint64_t id_value = 0;
  if (!read_uint(*id, id_value) || id_value == 0 || id_value > 0xFFFFFFFFu) {
    return failure(Errc::invalid_field, where + ".id: expected a nonzero 32-bit id");
  }
  entity.id = static_cast<std::uint32_t>(id_value);

  if (const cbor::Value* name = field(value, "name")) {
    std::string_view text;
    if (!read_text(*name, text)) return failure(Errc::invalid_field, where + ".name: expected text");
    entity.name = std::string(text);
  }

  if (const cbor::Value* parent = field(value, "parent")) {
    std::uint64_t parent_value = 0;
    if (!read_uint(*parent, parent_value) || parent_value == 0 || parent_value > 0xFFFFFFFFu) {
      return failure(Errc::invalid_field, where + ".parent: expected a nonzero 32-bit id");
    }
    entity.parent = static_cast<std::uint32_t>(parent_value);
  }

  if (const cbor::Value* tags = field(value, "tags")) {
    if (tags->type != cbor::Type::array) return failure(Errc::invalid_field, where + ".tags: expected an array");
    if (tags->items.size() > kMaxTags) return failure(Errc::too_many_tags, where + ".tags");
    for (const cbor::Value& item : tags->items) {
      std::string_view text;
      if (!read_text(item, text) || text.empty()) {
        return failure(Errc::invalid_field, where + ".tags: expected non-empty text");
      }
      if (std::find(entity.tags.begin(), entity.tags.end(), text) != entity.tags.end()) {
        return failure(Errc::duplicate_tag, where + ".tags: " + std::string(text));
      }
      entity.tags.emplace_back(text);
    }
  }

  if (const cbor::Value* layer = field(value, "layer")) {
    std::uint64_t layer_value = 0;
    if (!read_uint(*layer, layer_value) || layer_value > kMaxLayer) {
      return failure(Errc::invalid_layer, where + ".layer: expected 0..63");
    }
    entity.layer = static_cast<std::uint8_t>(layer_value);
  }

  if (const cbor::Value* components = field(value, "components")) {
    if (components->type != cbor::Type::map) {
      return failure(Errc::invalid_field, where + ".components: expected a map");
    }
    if (components->entries.size() > kMaxComponents) {
      return failure(Errc::too_many_components, where + ".components");
    }
    for (const cbor::Member& entry : components->entries) {
      std::string_view key;
      if (!read_text(entry.first, key)) {
        return failure(Errc::invalid_field, where + ".components: expected text keys");
      }
      if (key == "transform") {
        Transform transform;
        if (!read_transform(entry.second, transform, warnings, where + ".components.transform")) {
          return failure(Errc::invalid_field, where + ".components.transform");
        }
        entity.transform = transform;
      } else if (key == "mesh" || key == "rule") {
        std::string_view text;
        if (!read_text(entry.second, text) || text.empty()) {
          return failure(Errc::invalid_field,
                         where + ".components." + std::string(key) + ": expected non-empty text");
        }
        auto& target = key == "mesh" ? entity.mesh : entity.rule;
        target = std::string(text);
      } else {
        warnings.push_back({where + ".components", std::string(key)});
      }
    }
  }

  if (const cbor::Value* prefab = field(value, "prefabCid")) {
    std::string_view text;
    if (!read_text(*prefab, text) || text.empty()) {
      return failure(Errc::invalid_field, where + ".prefabCid: expected non-empty text");
    }
    entity.prefab_cid = std::string(text);
  }

  if (const cbor::Value* overrides = field(value, "overrides")) {
    if (overrides->type != cbor::Type::map) {
      return failure(Errc::invalid_field, where + ".overrides: expected a map");
    }
    entity.overrides = *overrides;
  }

  for (const cbor::Member& entry : value.entries) {
    std::string_view key;
    if (!read_text(entry.first, key)) return failure(Errc::invalid_field, where + ": expected text keys");
    if (key != "id" && key != "name" && key != "parent" && key != "tags" && key != "layer" &&
        key != "components" && key != "prefabCid" && key != "overrides") {
      warnings.push_back({where, std::string(key)});
    }
  }
  return {};
}

// Every invariant load() and save() share: ids, limits, root, parents, cycles.
// Sorts entities by id (spec 27 sorts before writing).
Failure validate(Document& document) {
  if (document.entities.size() > kMaxEntities) return failure(Errc::too_many_entities, "entities");
  std::sort(document.entities.begin(), document.entities.end(),
            [](const Entity& a, const Entity& b) { return a.id < b.id; });

  std::unordered_map<std::uint32_t, std::size_t> index;
  index.reserve(document.entities.size());
  for (std::size_t i = 0; i < document.entities.size(); ++i) {
    const Entity& entity = document.entities[i];
    const std::string where = "entity " + std::to_string(entity.id);
    if (entity.id == 0) return failure(Errc::invalid_field, "entity id 0 is reserved");
    if (!index.emplace(entity.id, i).second) return failure(Errc::duplicate_id, where);
    if (entity.tags.size() > kMaxTags) return failure(Errc::too_many_tags, where);
    if (entity.layer > kMaxLayer) return failure(Errc::invalid_layer, where);
    for (std::size_t t = 0; t < entity.tags.size(); ++t) {
      if (entity.tags[t].empty()) return failure(Errc::invalid_field, where + " tag is empty");
      for (std::size_t u = 0; u < t; ++u) {
        if (entity.tags[u] == entity.tags[t]) return failure(Errc::duplicate_tag, where + " tag " + entity.tags[t]);
      }
    }
    if (entity.mesh && entity.mesh->empty()) return failure(Errc::invalid_field, where + " mesh is empty");
    if (entity.rule && entity.rule->empty()) return failure(Errc::invalid_field, where + " rule is empty");
    if (entity.prefab_cid && entity.prefab_cid->empty()) {
      return failure(Errc::invalid_field, where + " prefabCid is empty");
    }
  }

  if (!index.contains(document.root)) {
    return failure(Errc::root_missing, "root " + std::to_string(document.root));
  }
  for (const Entity& entity : document.entities) {
    if (entity.parent && !index.contains(*entity.parent)) {
      return failure(Errc::unknown_parent,
                     "entity " + std::to_string(entity.id) + " parent " + std::to_string(*entity.parent));
    }
  }

  // Iterative colouring: 0 unvisited, 1 on the current walk, 2 settled.
  // Settled nodes are never revisited, so a 1 met here belongs to this walk.
  std::vector<std::uint8_t> state(document.entities.size(), 0);
  std::vector<std::size_t> walk;
  for (std::size_t i = 0; i < document.entities.size(); ++i) {
    std::size_t cursor = i;
    walk.clear();
    while (true) {
      if (state[cursor] == 2) break;
      if (state[cursor] == 1) {
        return failure(Errc::cycle, "entity " + std::to_string(document.entities[cursor].id));
      }
      state[cursor] = 1;
      walk.push_back(cursor);
      const Entity& entity = document.entities[cursor];
      if (!entity.parent) break;
      cursor = index.at(*entity.parent);
    }
    for (const std::size_t visited : walk) state[visited] = 2;
  }
  return {};
}

cbor::Value text_value(std::string_view text) {
  cbor::Value value;
  value.type = cbor::Type::text;
  value.string = std::string(text);
  return value;
}

cbor::Value uint_value(std::uint64_t raw) {
  cbor::Value value;
  value.type = cbor::Type::uint;
  value.u = raw;
  return value;
}

cbor::Value real_value(double raw) {
  cbor::Value value;
  value.type = cbor::Type::real;
  value.real = raw;
  return value;
}

cbor::Value map_value() {
  cbor::Value value;
  value.type = cbor::Type::map;
  return value;
}

cbor::Value array_value() {
  cbor::Value value;
  value.type = cbor::Type::array;
  return value;
}

double units(math::Fixed value) noexcept { return static_cast<double>(value.raw()) / kFixedScale; }

cbor::Value vec3_value(const math::FixedVec3& vec) {
  cbor::Value value = array_value();
  value.items.reserve(3);
  for (std::size_t i = 0; i < 3; ++i) value.items.push_back(real_value(units(vec[i])));
  return value;
}

cbor::Value transform_value(const Transform& transform) {
  cbor::Value value = map_value();
  value.entries.emplace_back(text_value("translation"), vec3_value(transform.translation));
  value.entries.emplace_back(text_value("rotation"), vec3_value(transform.rotation));
  value.entries.emplace_back(text_value("scale"), vec3_value(transform.scale));
  return value;
}

cbor::Value entity_value(const Entity& entity) {
  cbor::Value value = map_value();
  value.entries.emplace_back(text_value("id"), uint_value(entity.id));
  if (!entity.name.empty()) value.entries.emplace_back(text_value("name"), text_value(entity.name));
  if (entity.parent) value.entries.emplace_back(text_value("parent"), uint_value(*entity.parent));
  if (!entity.tags.empty()) {
    cbor::Value tags = array_value();
    tags.items.reserve(entity.tags.size());
    for (const std::string& tag : entity.tags) tags.items.push_back(text_value(tag));
    value.entries.emplace_back(text_value("tags"), std::move(tags));
  }
  if (entity.layer != 0) value.entries.emplace_back(text_value("layer"), uint_value(entity.layer));
  if (entity.transform || entity.mesh || entity.rule) {
    cbor::Value components = map_value();
    if (entity.transform) {
      components.entries.emplace_back(text_value("transform"), transform_value(*entity.transform));
    }
    if (entity.mesh) components.entries.emplace_back(text_value("mesh"), text_value(*entity.mesh));
    if (entity.rule) components.entries.emplace_back(text_value("rule"), text_value(*entity.rule));
    value.entries.emplace_back(text_value("components"), std::move(components));
  }
  if (entity.prefab_cid) value.entries.emplace_back(text_value("prefabCid"), text_value(*entity.prefab_cid));
  if (entity.overrides) value.entries.emplace_back(text_value("overrides"), *entity.overrides);
  return value;
}

}  // namespace

std::error_code make_error_code(Errc value) noexcept {
  static const SceneCategory category;
  return {static_cast<int>(value), category};
}

void MigrationRegistry::add(Migration migration) { migrations_.push_back(migration); }

const Migration* MigrationRegistry::find(std::string_view word) const noexcept {
  for (const Migration& migration : migrations_) {
    if (migration.from == word) return &migration;
  }
  return nullptr;
}

const MigrationRegistry& builtin_migrations() {
  static const MigrationRegistry registry;
  return registry;
}

Loaded load(std::string_view bytes, const MigrationRegistry& registry) {
  if (bytes.size() > kMaxSceneBytes) return load_failure(Errc::file_too_large, "scene is larger than 16 MiB");

  cbor::Result decoded = cbor::decode(bytes);
  if (decoded.error != cbor::Error::none) {
    return load_failure(Errc::decode_failed, "CBOR decode failed at byte " + std::to_string(decoded.offset));
  }
  cbor::Value root = std::move(decoded.value);
  if (root.type != cbor::Type::map) return load_failure(Errc::invalid_field, "scene: expected a map");

  const cbor::Value* word = field(root, "schemaWord");
  std::string_view current;
  if (!word || !read_text(*word, current)) return load_failure(Errc::schema_word_missing, "schemaWord");
  std::string word_value(current);
  std::size_t hops = 0;
  while (word_value != kSchemaWord) {
    if (hops == kMaxMigrationHops) return load_failure(Errc::migration_loop, word_value);
    const Migration* migration = registry.find(word_value);
    if (!migration) return load_failure(Errc::schema_word_unsupported, word_value);
    const std::string target(migration->to);
    migration->apply(root);
    const cbor::Value* produced = field(root, "schemaWord");
    std::string_view produced_word;
    if (!produced || !read_text(*produced, produced_word) || produced_word != target) {
      return load_failure(Errc::migration_failed, word_value + " -> " + target);
    }
    word_value.assign(produced_word);
    ++hops;
  }

  const cbor::Value* root_field = field(root, "root");
  if (!root_field) return load_failure(Errc::missing_field, "root");
  std::uint64_t root_id = 0;
  if (!read_uint(*root_field, root_id) || root_id == 0 || root_id > 0xFFFFFFFFu) {
    return load_failure(Errc::invalid_field, "root: expected a nonzero 32-bit id");
  }

  const cbor::Value* entities = field(root, "entities");
  if (!entities) return load_failure(Errc::missing_field, "entities");
  if (entities->type != cbor::Type::array) return load_failure(Errc::invalid_field, "entities: expected an array");
  if (entities->items.size() > kMaxEntities) return load_failure(Errc::too_many_entities, "entities");

  Loaded out;
  out.document.root = static_cast<std::uint32_t>(root_id);
  out.document.entities.reserve(entities->items.size());
  for (std::size_t i = 0; i < entities->items.size(); ++i) {
    Entity entity;
    const Failure parsed = parse_entity(entities->items[i], i, entity, out.warnings);
    if (parsed.failed) return load_failure(parsed.code, parsed.detail);
    out.document.entities.push_back(std::move(entity));
  }

  const Failure checked = validate(out.document);
  if (checked.failed) return load_failure(checked.code, checked.detail);

  for (const cbor::Member& entry : root.entries) {
    std::string_view key;
    if (!read_text(entry.first, key)) return load_failure(Errc::invalid_field, "scene: expected text keys");
    if (key != "schemaWord" && key != "root" && key != "entities") {
      out.warnings.push_back({"", std::string(key)});
    }
  }
  return out;
}

Loaded load_file(const std::filesystem::path& path, const MigrationRegistry& registry) {
  std::error_code size_error;
  const std::uintmax_t size = std::filesystem::file_size(path, size_error);
  if (size_error) return load_failure(Errc::file_missing, path.string());
  if (size > kMaxSceneBytes) return load_failure(Errc::file_too_large, path.string());
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return load_failure(Errc::file_missing, path.string());
  std::string bytes(static_cast<std::size_t>(size), '\0');
  if (size != 0) {
    stream.read(bytes.data(), static_cast<std::streamsize>(size));
    if (!stream) return load_failure(Errc::file_missing, path.string() + ": read failed");
  }
  return load(bytes, registry);
}

Saved save(const Document& document) {
  Document copy = document;
  Saved out;
  const Failure checked = validate(copy);
  if (checked.failed) {
    out.error = make_error_code(checked.code);
    out.detail = checked.detail;
    return out;
  }

  cbor::Value root = map_value();
  root.entries.emplace_back(text_value("schemaWord"), text_value(kSchemaWord));
  root.entries.emplace_back(text_value("root"), uint_value(copy.root));
  cbor::Value entities = array_value();
  entities.items.reserve(copy.entities.size());
  for (const Entity& entity : copy.entities) entities.items.push_back(entity_value(entity));
  root.entries.emplace_back(text_value("entities"), std::move(entities));

  const cbor::Error encoded = cbor::encode(root, out.bytes);
  if (encoded != cbor::Error::none) {
    out.bytes.clear();
    out.error = make_error_code(Errc::invalid_field);
    out.detail = "CBOR encode failed with error " + std::to_string(static_cast<int>(encoded));
  }
  return out;
}

std::vector<std::uint32_t> parent_before_child_order(const Document& document) {
  const std::size_t count = document.entities.size();
  std::unordered_map<std::uint32_t, std::size_t> index;
  index.reserve(count);
  for (std::size_t i = 0; i < count; ++i) index.emplace(document.entities[i].id, i);

  std::vector<std::vector<std::uint32_t>> children(count);
  std::priority_queue<std::uint32_t, std::vector<std::uint32_t>, std::greater<>> ready;
  for (const Entity& entity : document.entities) {
    if (!entity.parent) {
      ready.push(entity.id);
    } else {
      const auto parent = index.find(*entity.parent);
      if (parent == index.end()) return {};  // unresolvable parent
      children[parent->second].push_back(entity.id);
    }
  }

  std::vector<std::uint32_t> order;
  order.reserve(count);
  while (!ready.empty()) {
    const std::uint32_t id = ready.top();
    ready.pop();
    order.push_back(id);
    for (const std::uint32_t child : children[index.at(id)]) ready.push(child);
  }
  if (order.size() != count) return {};  // cycle
  return order;
}

}  // namespace poko::scene
