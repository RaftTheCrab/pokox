// Spec 27 runtime half: archetypes, world transforms from
// parent_before_child_order, asset handles and deferred structural changes.
#include "poko/scene/runtime.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

using poko::math::Fixed;
using poko::math::FixedVec3;
using namespace poko::scene;

int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

Fixed fx(double value) { return Fixed::from_raw(static_cast<std::int32_t>(value * 65536.0)); }
FixedVec3 vec(double x, double y, double z) { return FixedVec3{fx(x), fx(y), fx(z)}; }

constexpr std::int32_t kTolerance = 16;  // raw Q16.16 units

bool near_fixed(Fixed value, double expected) {
  const std::int64_t delta = static_cast<std::int64_t>(value.raw()) -
                             static_cast<std::int64_t>(fx(expected).raw());
  return delta <= kTolerance && delta >= -kTolerance;
}

Entity make_entity(std::uint32_t id, std::uint32_t parent = 0) {
  Entity entity;
  entity.id = id;
  entity.name = "e" + std::to_string(id);
  if (parent != 0) entity.parent = parent;
  return entity;
}

void test_asset_table() {
  AssetTable table;
  const AssetHandle first = table.acquire("meshes/cube.pkmesh");
  const AssetHandle second = table.acquire("meshes/cube.pkmesh");
  CHECK(first.valid());
  CHECK(first == second);
  CHECK(table.refcount(first) == 2u);
  CHECK(table.key(second) == "meshes/cube.pkmesh");
  CHECK(table.live() == 1u);

  CHECK(table.release(first));
  CHECK(table.refcount(second) == 1u);
  CHECK(!table.release(AssetHandle{}));
  CHECK(table.acquire("") .valid() == false);

  CHECK(table.release(second));
  CHECK(table.live() == 0u);
  CHECK(table.refcount(first) == 0u);
  CHECK(table.key(first).empty());
  CHECK(!table.release(second));  // the retired handle stays retired

  const AssetHandle third = table.acquire("meshes/cube.pkmesh");
  CHECK(third.valid());
  CHECK(!(third == first));  // the slot's generation moved on
  CHECK(table.key(third) == "meshes/cube.pkmesh");
  CHECK(table.release(third));

  AssetTable full;
  for (std::size_t i = 0; i < full.capacity(); ++i) {
    CHECK(full.acquire("key" + std::to_string(i)).valid());
  }
  CHECK(!full.acquire("one-too-many").valid());
}

void test_world_transforms() {
  Document document;
  document.root = 1;

  Entity root = make_entity(1);
  root.transform = Transform{};
  root.transform->translation = vec(1.0, 0.0, 0.0);
  document.entities.push_back(root);

  Entity child = make_entity(2, 1);
  child.transform = Transform{};
  child.transform->translation = vec(0.0, 1.0, 0.0);
  document.entities.push_back(child);

  AssetTable assets;
  BuiltWorld built = World::build(document, assets);
  CHECK(!built.error);
  CHECK(built.world.entity_count() == 2);
  CHECK(built.world.at(0).id == 1);
  CHECK(built.world.at(1).id == 2);

  const WorldTransform* child_world = built.world.world_transform_of(2);
  CHECK(child_world != nullptr);
  CHECK(near_fixed(child_world->translation.x, 1.0));
  CHECK(near_fixed(child_world->translation.y, 1.0));
  CHECK(near_fixed(child_world->translation.z, 0.0));

  // Parent yaw of 90 degrees carries the child's local +x to world -z.
  Document yawed;
  Entity pivot = make_entity(1);
  pivot.transform = Transform{};
  pivot.transform->rotation = vec(1.5707963267948966, 0.0, 0.0);
  yawed.entities.push_back(pivot);
  Entity offset = make_entity(2, 1);
  offset.transform = Transform{};
  offset.transform->translation = vec(1.0, 0.0, 0.0);
  yawed.entities.push_back(offset);

  BuiltWorld rotated = World::build(yawed, assets);
  CHECK(!rotated.error);
  const WorldTransform* offset_world = rotated.world.world_transform_of(2);
  CHECK(offset_world != nullptr);
  CHECK(near_fixed(offset_world->translation.x, 0.0));
  CHECK(near_fixed(offset_world->translation.z, -1.0));

  // Parent scale multiplies a child's translation and scale.
  Document scaled;
  Entity parent = make_entity(1);
  parent.transform = Transform{};
  parent.transform->scale = vec(2.0, 2.0, 2.0);
  scaled.entities.push_back(parent);
  Entity scaled_child = make_entity(2, 1);
  scaled_child.transform = Transform{};
  scaled_child.transform->translation = vec(1.0, 0.0, 0.0);
  scaled.entities.push_back(scaled_child);

  BuiltWorld sized = World::build(scaled, assets);
  CHECK(!sized.error);
  const WorldTransform* sized_world = sized.world.world_transform_of(2);
  CHECK(sized_world != nullptr);
  CHECK(near_fixed(sized_world->translation.x, 2.0));
  CHECK(near_fixed(sized_world->scale.x, 2.0));

  // An entity without a local transform inherits its parent's world transform.
  Document inherited;
  Entity holder = make_entity(1);
  holder.transform = Transform{};
  holder.transform->translation = vec(3.0, 0.0, 0.0);
  inherited.entities.push_back(holder);
  inherited.entities.push_back(make_entity(2, 1));

  BuiltWorld carried = World::build(inherited, assets);
  CHECK(!carried.error);
  const WorldTransform* carried_world = carried.world.world_transform_of(2);
  CHECK(carried_world != nullptr);
  CHECK(near_fixed(carried_world->translation.x, 3.0));
  CHECK(!has(carried.world.find(2)->components, Component::transform));
}

void test_archetypes() {
  Document document;
  document.root = 1;

  Entity transformed = make_entity(1);
  transformed.transform = Transform{};
  document.entities.push_back(transformed);

  Entity drawn = make_entity(2);
  drawn.mesh = "meshes/a.pkmesh";
  document.entities.push_back(drawn);

  document.entities.push_back(make_entity(3));  // no components

  Entity drawn_and_moved = make_entity(4);
  drawn_and_moved.transform = Transform{};
  drawn_and_moved.mesh = "meshes/b.pkmesh";
  document.entities.push_back(drawn_and_moved);

  AssetTable assets;
  BuiltWorld built = World::build(document, assets);
  CHECK(!built.error);
  const World& world = built.world;

  const std::span<const std::uint32_t> moving = world.archetype(Component::transform);
  CHECK(moving.size() == 1);
  CHECK(moving.size() == 1 && world.at(moving[0]).id == 1);

  const std::span<const std::uint32_t> both = world.archetype(Component::transform | Component::mesh);
  CHECK(both.size() == 1);
  CHECK(both.size() == 1 && world.at(both[0]).id == 4);

  const std::span<const std::uint32_t> plain = world.archetype(Component::none);
  CHECK(plain.size() == 1);
  CHECK(plain.size() == 1 && world.at(plain[0]).id == 3);

  CHECK(world.find(4) != nullptr);
  CHECK(world.index_of(99) == kNoIndex);
  CHECK(world.find(99) == nullptr);

  // Mesh entities carry a shared handle per key.
  const AssetHandle a = world.find(2)->mesh;
  CHECK(a.valid());
  CHECK(assets.key(a) == "meshes/a.pkmesh");
  CHECK(world.find(1)->mesh.valid() == false);
}

void test_command_buffer() {
  Document document;
  document.root = 1;
  Entity root = make_entity(1);
  root.transform = Transform{};
  document.entities.push_back(root);
  document.entities.push_back(make_entity(2, 1));
  document.entities.push_back(make_entity(3, 2));

  AssetTable assets;
  CommandBuffer commands;
  CHECK(commands.despawn(2));
  CHECK(commands.reparent(3, 1));
  Entity spawned = make_entity(4, 3);
  spawned.mesh = "meshes/new.pkmesh";
  CHECK(commands.spawn(spawned));
  CHECK(commands.reparent(1, 3));  // would fold the root under its own grandchild
  CHECK(commands.despawn(99));     // unknown target
  CHECK(commands.size() == 5);
  CHECK(!commands.spawn(make_entity(0)));

  CommandBuffer::Applied applied = commands.flush(document, assets);
  CHECK(!applied.error);
  CHECK(applied.applied == 3);
  CHECK(applied.rejected == 2);
  CHECK(commands.size() == 0);
  CHECK(applied.world.entity_count() == 3);
  CHECK(applied.world.find(2) == nullptr);
  CHECK(applied.world.find(3)->parent == 1);
  CHECK(applied.world.find(4)->parent == 3);
  CHECK(applied.world.find(1)->parent == 0);

  CommandBuffer duplicate;
  CHECK(duplicate.spawn(make_entity(1)));
  CommandBuffer::Applied refused = duplicate.flush(document, assets);
  CHECK(refused.rejected == 1);
  CHECK(refused.applied == 0);
  CHECK(refused.world.entity_count() == 3);
}

void test_world_owns_asset_references() {
  Document document;
  Entity cube = make_entity(1);
  cube.mesh = std::string("meshes/cube.pkmesh");
  document.entities.push_back(cube);
  document.root = 1;

  AssetTable assets;
  AssetHandle handle;
  {
    BuiltWorld built = World::build(document, assets);
    CHECK(!built.error);
    handle = built.world.at(0).mesh;
    CHECK(handle.valid());
    CHECK(assets.refcount(handle) == 1u);  // the world is the only holder
    CHECK(assets.live() == 1u);

    // Moving a world moves the reference with it, it does not take a second.
    World moved = std::move(built.world);
    CHECK(assets.refcount(handle) == 1u);
    CHECK(moved.at(0).mesh == handle);
  }
  CHECK(assets.refcount(handle) == 0u);  // dying released what build acquired
  CHECK(assets.live() == 0u);

  // A flush rebuilds the world every tick; the key must not gain a reference
  // per tick, which is what made refcount() meaningless before the fix.
  CommandBuffer commands;
  CHECK(commands.spawn(make_entity(2)));
  {
    CommandBuffer::Applied applied = commands.flush(document, assets);
    CHECK(applied.applied == 1);
    const AssetHandle tick_handle = applied.world.at(0).mesh;
    CHECK(tick_handle.valid());
    CHECK(assets.key(tick_handle) == "meshes/cube.pkmesh");
    CHECK(assets.refcount(tick_handle) == 1u);
  }
  CHECK(assets.live() == 0u);
}

void test_cycle_is_rejected() {
  Document document;
  Entity a = make_entity(1, 2);
  Entity b = make_entity(2, 1);
  document.entities.push_back(a);
  document.entities.push_back(b);

  AssetTable assets;
  BuiltWorld built = World::build(document, assets);
  CHECK(built.error);
  CHECK(built.world.entity_count() == 0);
  CHECK(!built.detail.empty());
}

}  // namespace

int main() {
  test_asset_table();
  test_world_transforms();
  test_archetypes();
  test_command_buffer();
  test_world_owns_asset_references();
  test_cycle_is_rejected();
  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::fprintf(stdout, "SCENE_RUNTIME_OK\n");
  return 0;
}
