#pragma once

#include "poko/mute/stdlib_world.hpp"
#include "poko/scene/runtime.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace poko::shell {

// DEMO-PROJ: the one place a script handle meets a scene entity.
//
// The scene World is immutable - built from a Document and rebuilt on flush -
// so this layer projects transforms only; it cannot create or remove scene
// entities. Spawn/despawn rendering needs a mutable scene world and is not
// covered here.
class WorldProjection {
 public:
  // Binds one script handle to one scene entity id. Rebinding either side
  // replaces the earlier pair, so a scene entity is driven by at most one
  // scripted entity.
  void bind(std::uint32_t handle, std::uint32_t scene_id);
  void unbind(std::uint32_t scene_id);
  void clear() noexcept;

  // The script handle bound to `scene_id`, or 0 when the entity is unbound.
  [[nodiscard]] std::uint32_t handle_for(std::uint32_t scene_id) const noexcept;
  [[nodiscard]] std::size_t size() const noexcept { return pairs_.size(); }

  // The pose the renderer should draw at dense `index`: the built transform
  // with its translation replaced by the script position and its rotation by a
  // yaw-only basis (the hostcall surface carries no pitch or roll). Scale and
  // the built parent chain stay as the document produced them. Unbound
  // entities, and handles the script world has since retired, draw as built.
  [[nodiscard]] scene::WorldTransform pose(const scene::World& world, std::size_t index,
                                           const mute::WorldHostContext& script) const;

 private:
  std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs_;  // scene id -> handle
};

}  // namespace poko::shell
