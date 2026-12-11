// Spec 27: `.pkx` scene document — canonical save, validated load, hierarchy,
// limits, unknown-key warnings and schema-word migrations.
#include "poko/scene/scene.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using poko::cbor::Type;
using poko::cbor::Value;
using poko::math::Fixed;
using poko::math::FixedVec3;
using poko::scene::Document;
using poko::scene::Entity;
using poko::scene::Errc;
using poko::scene::Transform;

Value text(std::string_view value) {
  Value out;
  out.type = Type::text;
  out.string = std::string(value);
  return out;
}

Value number(std::uint64_t raw) {
  Value out;
  out.type = Type::uint;
  out.u = raw;
  return out;
}

Value real(double raw) {
  Value out;
  out.type = Type::real;
  out.real = raw;
  return out;
}

Value array() {
  Value out;
  out.type = Type::array;
  return out;
}

Value map() {
  Value out;
  out.type = Type::map;
  return out;
}

Value entity_map(std::uint32_t id) {
  Value out = map();
  out.entries.emplace_back(text("id"), number(id));
  return out;
}

std::string bytes_of(const std::vector<std::uint8_t>& data) {
  return std::string(reinterpret_cast<const char*>(data.data()), data.size());
}

poko::scene::Loaded load_value(const Value& root) {
  std::vector<std::uint8_t> encoded;
  CHECK(poko::cbor::encode(root, encoded) == poko::cbor::Error::none);
  return poko::scene::load(bytes_of(encoded));
}

// A valid two-entity scene is the base most rejection tests mutate.
Value valid_scene() {
  Value root = map();
  root.entries.emplace_back(text("schemaWord"), text("WobblyMango"));
  root.entries.emplace_back(text("root"), number(1));
  Value entities = array();
  Value first = entity_map(1);
  first.entries.emplace_back(text("name"), text("floor"));
  Value second = entity_map(2);
  second.entries.emplace_back(text("parent"), number(1));
  entities.items.push_back(std::move(first));
  entities.items.push_back(std::move(second));
  root.entries.emplace_back(text("entities"), std::move(entities));
  return root;
}

void replace_entities(Value& root, Value entities) {
  for (poko::cbor::Member& entry : root.entries) {
    if (entry.first.type == Type::text && entry.first.string && *entry.first.string == "entities") {
      entry.second = std::move(entities);
      return;
    }
  }
  root.entries.emplace_back(text("entities"), std::move(entities));
}

void test_round_trip_is_a_fixed_point() {
  Document document;
  document.root = 1;
  Entity floor;
  floor.id = 1;
  floor.name = "floor";
  floor.tags = {"static", "ground"};
  floor.layer = 3;
  Transform transform;
  transform.translation = FixedVec3{Fixed::from_raw(65536), Fixed::from_raw(-131072), Fixed::from_raw(32768)};
  transform.scale = FixedVec3{Fixed::from_raw(131072), Fixed::from_raw(131072), Fixed::from_raw(131072)};
  transform.rotation = FixedVec3{Fixed::from_raw(0), Fixed::from_raw(16384), Fixed::from_raw(0)};
  floor.transform = transform;
  floor.mesh = "meshes/floor.pms";
  floor.rule = "demo.spin";

  Entity lamp;
  lamp.id = 7;
  lamp.parent = 1;
  lamp.layer = 63;

  document.entities.push_back(lamp);  // deliberately out of order
  document.entities.push_back(floor);

  const poko::scene::Saved saved = poko::scene::save(document);
  CHECK(saved.error.value() == 0);
  CHECK(!saved.bytes.empty());

  const poko::scene::Loaded loaded = poko::scene::load(bytes_of(saved.bytes));
  CHECK(loaded.error.value() == 0);
  CHECK(loaded.warnings.empty());
  CHECK(loaded.document.root == 1);
  CHECK(loaded.document.entities.size() == 2);
  CHECK(loaded.document.entities[0].id == 1);  // sorted by id
  CHECK(loaded.document.entities[1].id == 7);
  const Entity& round_tripped = loaded.document.entities[0];
  CHECK(round_tripped.name == "floor");
  CHECK(round_tripped.tags == std::vector<std::string>({"static", "ground"}));
  CHECK(round_tripped.layer == 3);
  CHECK(round_tripped.transform.has_value());
  CHECK(round_tripped.transform->translation == transform.translation);
  CHECK(round_tripped.transform->rotation == transform.rotation);
  CHECK(round_tripped.transform->scale == transform.scale);
  CHECK(round_tripped.mesh == "meshes/floor.pms");
  CHECK(round_tripped.rule == "demo.spin");
  CHECK(loaded.document.entities[1].parent == 1u);

  // Identical document -> identical bytes; reload -> re-save is byte-stable.
  const poko::scene::Saved again = poko::scene::save(loaded.document);
  CHECK(again.bytes == saved.bytes);
}

void test_numbers_quantize_deterministically() {
  Value root = valid_scene();
  Value entities = array();
  Value first = entity_map(1);
  Value components = map();
  Value transform = map();
  Value translation_items = array();
  translation_items.items.push_back(number(1));    // whole units
  translation_items.items.push_back(real(-2.5));   // fractional units
  translation_items.items.push_back(real(0.25));
  transform.entries.emplace_back(text("translation"), std::move(translation_items));
  components.entries.emplace_back(text("transform"), std::move(transform));
  first.entries.emplace_back(text("components"), std::move(components));
  entities.items.push_back(std::move(first));
  replace_entities(root, std::move(entities));

  const poko::scene::Loaded loaded = load_value(root);
  CHECK(loaded.error.value() == 0);
  CHECK(loaded.document.entities.size() == 1);
  CHECK(loaded.document.entities[0].transform.has_value());
  const FixedVec3& translation = loaded.document.entities[0].transform->translation;
  CHECK(translation[0] == Fixed::from_raw(65536));
  CHECK(translation[1] == Fixed::from_raw(-163840));
  CHECK(translation[2] == Fixed::from_raw(16384));

  // Saving writes the quantized value, so the document is a fixed point.
  const poko::scene::Saved saved = poko::scene::save(loaded.document);
  const poko::scene::Loaded reloaded = poko::scene::load(bytes_of(saved.bytes));
  CHECK(reloaded.error.value() == 0);
  CHECK(reloaded.document.entities[0].transform->translation == translation);
}

void test_rejections() {
  struct Case {
    const char* name;
    Errc expected;
  };

  {
    Value root = valid_scene();
    root.entries.erase(root.entries.begin());  // drop schemaWord
    const poko::scene::Loaded loaded = load_value(root);
    CHECK(loaded.error == Errc::schema_word_missing);
  }
  {
    Value root = valid_scene();
    root.entries[0].second = text("WobblyMango9");
    CHECK(load_value(root).error == Errc::schema_word_unsupported);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    entities.items.push_back(entity_map(1));
    entities.items.push_back(entity_map(1));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::duplicate_id);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value orphan = entity_map(2);
    orphan.entries.emplace_back(text("parent"), number(9));
    entities.items.push_back(entity_map(1));
    entities.items.push_back(std::move(orphan));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::unknown_parent);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = entity_map(1);
    first.entries.emplace_back(text("parent"), number(2));
    Value second = entity_map(2);
    second.entries.emplace_back(text("parent"), number(1));
    entities.items.push_back(std::move(first));
    entities.items.push_back(std::move(second));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::cycle);
  }
  {
    Value root = valid_scene();
    root.entries[1].second = number(42);  // root names no entity
    CHECK(load_value(root).error == Errc::root_missing);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = entity_map(1);
    first.entries.emplace_back(text("layer"), number(64));
    entities.items.push_back(std::move(first));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::invalid_layer);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = entity_map(1);
    Value tags = array();
    for (int i = 0; i < 9; ++i) tags.items.push_back(text("tag" + std::to_string(i)));
    first.entries.emplace_back(text("tags"), std::move(tags));
    entities.items.push_back(std::move(first));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::too_many_tags);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = entity_map(1);
    Value tags = array();
    tags.items.push_back(text("dup"));
    tags.items.push_back(text("dup"));
    first.entries.emplace_back(text("tags"), std::move(tags));
    entities.items.push_back(std::move(first));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::duplicate_tag);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = map();  // no id
    entities.items.push_back(std::move(first));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::missing_field);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    entities.items.push_back(entity_map(0));  // 0 is reserved
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::invalid_field);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    Value first = entity_map(1);
    Value components = map();
    Value transform = map();
    transform.entries.emplace_back(text("scale"), text("big"));  // not a vector
    components.entries.emplace_back(text("transform"), std::move(transform));
    first.entries.emplace_back(text("components"), std::move(components));
    entities.items.push_back(std::move(first));
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::invalid_field);
  }
  {
    Value array_root = array();
    const poko::scene::Loaded loaded = load_value(array_root);
    CHECK(loaded.error == Errc::invalid_field);
  }
  {
    Value root = valid_scene();
    root.entries.emplace_back(number(7), number(1));  // integer key
    CHECK(load_value(root).error == Errc::invalid_field);
  }
  {
    const poko::scene::Loaded loaded = poko::scene::load(std::string_view("\x9F", 1));
    CHECK(loaded.error == Errc::decode_failed);
  }
  {
    Value root = valid_scene();
    Value entities = array();
    for (std::uint32_t i = 0; i < 4; ++i) entities.items.push_back(entity_map(1));  // 4 duplicates
    replace_entities(root, std::move(entities));
    CHECK(load_value(root).error == Errc::duplicate_id);
  }
}

void test_unknown_keys_warn() {
  Value root = valid_scene();
  root.entries.emplace_back(text("zones"), array());
  Value entities = array();
  Value first = entity_map(1);
  first.entries.emplace_back(text("weight"), number(4));
  Value components = map();
  components.entries.emplace_back(text("collider"), map());
  Value transform = map();
  transform.entries.emplace_back(text("shear"), number(1));
  components.entries.emplace_back(text("transform"), std::move(transform));
  first.entries.emplace_back(text("components"), std::move(components));
  entities.items.push_back(std::move(first));
  replace_entities(root, std::move(entities));

  const poko::scene::Loaded loaded = load_value(root);
  CHECK(loaded.error.value() == 0);
  CHECK(loaded.document.entities.size() == 1);
  CHECK(loaded.warnings.size() == 4);
  bool saw_zones = false, saw_weight = false, saw_collider = false, saw_shear = false;
  for (const poko::scene::Warning& warning : loaded.warnings) {
    if (warning.where.empty() && warning.key == "zones") saw_zones = true;
    if (warning.where == "entities[0]" && warning.key == "weight") saw_weight = true;
    if (warning.where == "entities[0].components" && warning.key == "collider") saw_collider = true;
    if (warning.where == "entities[0].components.transform" && warning.key == "shear") saw_shear = true;
  }
  CHECK(saw_zones);
  CHECK(saw_weight);
  CHECK(saw_collider);
  CHECK(saw_shear);
}

void test_prefab_data_survives() {
  Value root = valid_scene();
  Value entities = array();
  Value first = entity_map(1);
  first.entries.emplace_back(text("prefabCid"), text("prefabs/rock"));
  Value overrides = map();
  overrides.entries.emplace_back(text("scale"), real(2.0));
  first.entries.emplace_back(text("overrides"), std::move(overrides));
  entities.items.push_back(std::move(first));
  replace_entities(root, std::move(entities));

  const poko::scene::Loaded loaded = load_value(root);
  CHECK(loaded.error.value() == 0);
  CHECK(loaded.document.entities[0].prefab_cid == "prefabs/rock");
  CHECK(loaded.document.entities[0].overrides.has_value());

  const poko::scene::Saved saved = poko::scene::save(loaded.document);
  CHECK(saved.error.value() == 0);
  const poko::scene::Loaded reloaded = poko::scene::load(bytes_of(saved.bytes));
  CHECK(reloaded.error.value() == 0);
  CHECK(reloaded.document.entities[0].prefab_cid == "prefabs/rock");
  CHECK(reloaded.document.entities[0].overrides.has_value());
  CHECK(poko::scene::save(reloaded.document).bytes == saved.bytes);
}

void test_save_validates() {
  Document document;
  document.root = 1;
  Entity duplicate;
  duplicate.id = 1;
  document.entities.push_back(duplicate);
  document.entities.push_back(duplicate);
  const poko::scene::Saved saved = poko::scene::save(document);
  CHECK(saved.error == Errc::duplicate_id);
  CHECK(saved.bytes.empty());

  Document missing_root;
  missing_root.root = 9;
  Entity only;
  only.id = 1;
  missing_root.entities.push_back(only);
  CHECK(poko::scene::save(missing_root).error == Errc::root_missing);
}

void test_parent_before_child_order() {
  Document document;
  document.root = 1;
  Entity first;
  first.id = 1;
  Entity second;
  second.id = 2;
  second.parent = 1;
  Entity leaf;
  leaf.id = 5;
  leaf.parent = 2;
  Entity unrelated;
  unrelated.id = 9;
  document.entities = {leaf, unrelated, second, first};

  const std::vector<std::uint32_t> order = poko::scene::parent_before_child_order(document);
  CHECK(order == std::vector<std::uint32_t>({1, 2, 5, 9}));

  document.entities[0].parent = 5;  // cycles back to itself through 2
  CHECK(poko::scene::parent_before_child_order(document).empty());
}

void test_migrations() {
  // Old word -> current word, renaming a legacy key.
  const auto migrate_legacy = [](poko::cbor::Value& root) {
    for (poko::cbor::Member& entry : root.entries) {
      if (entry.first.type != Type::text || !entry.first.string) continue;
      if (*entry.first.string == "schemaWord") entry.second = text("WobblyMango");
      if (*entry.first.string == "rootId") entry.first = text("root");
    }
  };
  poko::scene::MigrationRegistry registry;
  registry.add({"WobblyMango0", "WobblyMango", migrate_legacy});

  Value legacy = map();
  legacy.entries.emplace_back(text("schemaWord"), text("WobblyMango0"));
  legacy.entries.emplace_back(text("rootId"), number(1));
  Value entities = array();
  entities.items.push_back(entity_map(1));
  legacy.entries.emplace_back(text("entities"), std::move(entities));
  std::vector<std::uint8_t> encoded;
  CHECK(poko::cbor::encode(legacy, encoded) == poko::cbor::Error::none);

  const poko::scene::Loaded migrated = poko::scene::load(bytes_of(encoded), registry);
  CHECK(migrated.error.value() == 0);
  CHECK(migrated.document.root == 1);
  CHECK(migrated.document.entities.size() == 1);

  // Without the registry the same bytes are rejected.
  CHECK(poko::scene::load(bytes_of(encoded)).error == Errc::schema_word_unsupported);

  // A migration that does not publish its target word fails loudly.
  poko::scene::MigrationRegistry broken;
  broken.add({"WobblyMango0", "WobblyMango", [](poko::cbor::Value&) {}});
  CHECK(poko::scene::load(bytes_of(encoded), broken).error == Errc::migration_failed);

  // A self-referencing word never reaches the current one.
  poko::scene::MigrationRegistry looping;
  looping.add({"WobblyMango0", "WobblyMango0",
               [](poko::cbor::Value& root) {
                 for (poko::cbor::Member& entry : root.entries) {
                   if (entry.first.type == Type::text && entry.first.string &&
                       *entry.first.string == "schemaWord") {
                     entry.second = text("WobblyMango0");
                   }
                 }
               }});
  CHECK(poko::scene::load(bytes_of(encoded), looping).error == Errc::migration_loop);
}

void test_file_round_trip() {
  Document document;
  document.root = 1;
  Entity only;
  only.id = 1;
  only.name = "solo";
  document.entities.push_back(only);

  const poko::scene::Saved saved = poko::scene::save(document);
  CHECK(saved.error.value() == 0);

  const std::filesystem::path path("pokox_scene_test_tmp.pkx");
  {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(saved.bytes.data()),
              static_cast<std::streamsize>(saved.bytes.size()));
  }
  const poko::scene::Loaded loaded = poko::scene::load_file(path);
  std::error_code removed;
  std::filesystem::remove(path, removed);
  CHECK(loaded.error.value() == 0);
  CHECK(loaded.document.entities.size() == 1);
  CHECK(loaded.document.entities[0].name == "solo");

  const poko::scene::Loaded missing = poko::scene::load_file("pokox_scene_test_absent.pkx");
  CHECK(missing.error == Errc::file_missing);
}
}  // namespace

int main() {
  test_round_trip_is_a_fixed_point();
  test_numbers_quantize_deterministically();
  test_rejections();
  test_unknown_keys_warn();
  test_prefab_data_survives();
  test_save_validates();
  test_parent_before_child_order();
  test_migrations();
  test_file_round_trip();
  if (failures != 0) std::fprintf(stderr, "%d scene check(s) failed\n", failures);
  return failures == 0 ? 0 : 1;
}
