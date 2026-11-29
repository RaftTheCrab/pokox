#include "poko/shell/world_projection.hpp"

#include <algorithm>

namespace poko::shell {

void WorldProjection::bind(std::uint32_t handle, std::uint32_t scene_id) {
  if (handle == 0 || scene_id == 0) return;
  pairs_.erase(std::remove_if(pairs_.begin(), pairs_.end(),
                              [&](const std::pair<std::uint32_t, std::uint32_t>& pair) {
                                return pair.first == scene_id || pair.second == handle;
                              }),
               pairs_.end());
  pairs_.emplace_back(scene_id, handle);
}

void WorldProjection::unbind(std::uint32_t scene_id) {
  pairs_.erase(std::remove_if(pairs_.begin(), pairs_.end(),
                              [&](const std::pair<std::uint32_t, std::uint32_t>& pair) {
                                return pair.first == scene_id;
                              }),
               pairs_.end());
}

void WorldProjection::clear() noexcept { pairs_.clear(); }

std::uint32_t WorldProjection::handle_for(std::uint32_t scene_id) const noexcept {
  for (const auto& pair : pairs_) {
    if (pair.first == scene_id) return pair.second;
  }
  return 0;
}

scene::WorldTransform WorldProjection::pose(const scene::World& world, std::size_t index,
                                            const mute::WorldHostContext& script) const {
  if (index >= world.entity_count()) return {};
  scene::WorldTransform out = world.world_transform(index);

  const std::uint32_t handle = handle_for(world.at(index).id);
  if (handle == 0) return out;

  const mute::WorldEntity* entity = mute::world_find(script, handle);
  if (entity == nullptr) return out;

  out.translation = entity->position;
  const math::FixedVec3 yaw_only{entity->yaw, math::Fixed::zero(), math::Fixed::zero()};
  out.rotation = scene::Fixed3::from_euler(yaw_only);
  return out;
}

}  // namespace poko::shell
