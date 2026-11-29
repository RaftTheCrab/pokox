#include "poko/shell/world_projection.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>

namespace {

using poko::math::Fixed;
using poko::math::FixedVec3;
using poko::mute::WorldHostContext;
using poko::scene::AssetTable;
using poko::scene::Document;
using poko::scene::Entity;
using poko::scene::Fixed3;
using poko::scene::Transform;
using poko::scene::World;
using poko::shell::WorldProjection;

Fixed fx(double value) {
  return Fixed::from_raw(static_cast<std::int32_t>(std::llround(value * 65536.0)));
}

Entity make_entity(std::uint32_t id, std::uint32_t parent, double x, double y, double z) {
  Entity entity;
  entity.id = id;
  if (parent != 0) entity.parent = parent;
  Transform transform;
  transform.translation = FixedVec3{fx(x), fx(y), fx(z)};
  entity.transform = transform;
  return entity;
}

struct Fixture {
  Document document;
  AssetTable assets;
  World world;

  Fixture() {
    document.root = 1;
    document.entities.push_back(make_entity(1, 0, 1, 2, 3));
    document.entities.push_back(make_entity(2, 1, 2, 0, 0));  // built world: (3, 2, 3)
    auto built = World::build(document, assets);
    assert(!built.error);
    world = std::move(built.world);
  }
};

void test_bound_entity_draws_at_script_pose() {
  Fixture fixture;
  WorldHostContext script;
  const std::uint32_t handle =
      poko::mute::world_spawn(script, 0, FixedVec3{fx(10), fx(0), fx(-5)}, fx(0.5));
  assert(handle != 0);

  WorldProjection map;
  map.bind(handle, 2);
  assert(map.size() == 1);
  assert(map.handle_for(2) == handle);
  assert(map.handle_for(1) == 0);

  const std::size_t child = fixture.world.index_of(2);
  assert(fixture.world.at(child).id == 2);
  const auto pose = map.pose(fixture.world, child, script);
  assert(pose.translation.x == fx(10));
  assert(pose.translation.y == Fixed::zero());
  assert(pose.translation.z == fx(-5));
  assert(pose.rotation == Fixed3::from_euler(FixedVec3{fx(0.5), Fixed::zero(), Fixed::zero()}));
  // Scale stays as the document produced it.
  assert(pose.scale.x == Fixed::one() && pose.scale.y == Fixed::one() && pose.scale.z == Fixed::one());

  // The parent keeps its built pose.
  const std::size_t parent = fixture.world.index_of(1);
  const auto parent_pose = map.pose(fixture.world, parent, script);
  assert(parent_pose.translation.x == fx(1));
  assert(parent_pose.translation.y == fx(2));
  assert(parent_pose.translation.z == fx(3));
}

void test_stale_handle_draws_as_built() {
  Fixture fixture;
  WorldHostContext script;
  const std::uint32_t handle =
      poko::mute::world_spawn(script, 0, FixedVec3{fx(10), fx(0), fx(-5)}, fx(0.5));
  WorldProjection map;
  map.bind(handle, 2);

  assert(poko::mute::world_despawn(script, handle));
  const std::size_t child = fixture.world.index_of(2);
  const auto pose = map.pose(fixture.world, child, script);
  const auto& built = fixture.world.world_transform(child);
  assert(pose.translation.x == built.translation.x);
  assert(pose.translation.y == built.translation.y);
  assert(pose.translation.z == built.translation.z);
  assert(pose.rotation == built.rotation);
}

void test_bind_replaces_both_sides() {
  Fixture fixture;
  WorldHostContext script;
  const std::uint32_t first =
      poko::mute::world_spawn(script, 0, FixedVec3{fx(1), fx(0), fx(0)}, Fixed::zero());
  const std::uint32_t second =
      poko::mute::world_spawn(script, 0, FixedVec3{fx(2), fx(0), fx(0)}, Fixed::zero());

  WorldProjection map;
  map.bind(first, 1);
  map.bind(first, 2);   // rebinding the handle moves it off entity 1
  assert(map.handle_for(1) == 0);
  assert(map.handle_for(2) == first);
  map.bind(second, 2);  // rebinding the entity drops the earlier handle
  assert(map.handle_for(2) == second);
  assert(map.size() == 1);

  map.unbind(2);
  assert(map.size() == 0);
  const std::size_t parent = fixture.world.index_of(1);
  const auto pose = map.pose(fixture.world, parent, script);
  assert(pose.translation.x == fx(1));
}

void test_pose_ignores_bad_index() {
  Fixture fixture;
  WorldHostContext script;
  WorldProjection map;
  const auto pose = map.pose(fixture.world, fixture.world.entity_count(), script);
  assert(pose.translation.x == Fixed::zero());
  assert(pose.translation.z == Fixed::zero());
}

}  // namespace

int main() {
  test_bound_entity_draws_at_script_pose();
  test_stale_handle_draws_as_built();
  test_bind_replaces_both_sides();
  test_pose_ignores_bad_index();
  std::cout << "world_projection_test: all checks passed\n";
  return 0;
}
