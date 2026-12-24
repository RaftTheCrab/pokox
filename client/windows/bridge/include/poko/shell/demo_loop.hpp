#pragma once

#include "poko/foundation/fixed.hpp"
#include "poko/mute/stdlib_camera.hpp"
#include "poko/mute/stdlib_world.hpp"
#include "poko/scene/runtime.hpp"
#include "poko/scene/scene.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace poko::shell {

// Third-person view framing the loop opens its viewport camera with. Poko stands
// 1.47 m, so the target sits at mid-torso; aiming at the arena centre instead
// opens the demo on the inside face of the pillar standing on the origin.
inline constexpr std::int32_t kDemoViewYawRaw = 39322;
inline constexpr std::int32_t kDemoViewPitchRaw = 22938;
inline constexpr std::int32_t kDemoFollowDistanceRaw = 393216;  // 6.0 m
inline constexpr std::int32_t kDemoFollowHeightRaw = 58982;     // 0.9 m

// G2-RERUN: the client's demo tick loop, headless and deterministic.
//
// One tick is the order the windowed shell runs: scripted input goes into the
// script world, the scene's rule runs once over that world through the MUT-43/44
// hostcall surface, the flush's delta is applied, and every bound scene entity
// gets the pose the renderer draws. The tick hash covers all of that state, so
// two runs that print the same line per tick ran the same simulation.
class DemoLoop {
 public:
  DemoLoop();
  ~DemoLoop();

  DemoLoop(const DemoLoop&) = delete;
  DemoLoop& operator=(const DemoLoop&) = delete;
  DemoLoop(DemoLoop&&) noexcept;
  DemoLoop& operator=(DemoLoop&&) noexcept;

  // Loads `.pkx` bytes, builds the scene world, spawns the script entities and
  // compiles `rule_source`. Fails when the document does not load, when the
  // root entity names a rule other than `rule_name`, when the rule does not
  // compile or has no `tick(n: i32) -> i32`. A failed open leaves the loop
  // closed and unchanged.
  [[nodiscard]] bool open(std::string_view pkx_bytes,
                          std::string_view rule_name,
                          std::string_view rule_source,
                          std::string* out_error);

  // Advances one tick and returns its hash; nullopt on a rule or hostcall
  // failure, with `out_error` filled.
  [[nodiscard]] std::optional<std::uint64_t> tick(std::string* out_error);

  [[nodiscard]] bool is_open() const noexcept;
  [[nodiscard]] std::uint32_t tick_index() const noexcept;
  [[nodiscard]] std::int32_t score() const noexcept;
  [[nodiscard]] const mute::WorldHostContext& world() const noexcept;
  // MUT-45: the host-owned cameras and, for the viewport, the aim in effect for
  // this tick. Presentation state — not part of the tick hash.
  [[nodiscard]] const mute::CameraHostContext& cameras() const noexcept;
  [[nodiscard]] std::optional<mute::CameraView> camera() const noexcept;
  // Host-side aim of the viewport camera, straight through the MUT-45 surface:
  // the windowed shell uses it to track the player and to take mouse input.
  // Pitch and distance are clamped like any other aim; a closed loop refuses.
  [[nodiscard]] bool set_camera_aim(const mute::CameraView& view) noexcept;
  // D22-01: interactive player input in camera space — x strafes right, z walks
  // away from the camera. The loop resolves it against the viewport camera's
  // yaw, normalizes it when longer than unit length, and walks the player at
  // 4.5 m/s inside the 16 m arena. Until the first call the loop keeps its
  // scripted path, so a headless run that never feeds input hashes exactly as
  // before; a closed loop refuses and returns false.
  [[nodiscard]] bool set_player_input(math::Fixed x, math::Fixed z) noexcept;
  // Drops the input and the position it built up; the next tick resumes the
  // scripted path.
  void clear_player_input() noexcept;
  [[nodiscard]] bool has_player_input() const noexcept;
  // RC-1 Phase 3: the demo bot. Spawns a second player-tag entity after the
  // player (the rule only ever reads tag rank 0, so a second rank is inert to
  // scoring) and moves it host-side like any other transform write, so bot
  // motion is covered by the tick hash and replicates like the player's.
  [[nodiscard]] std::uint32_t spawn_bot(math::FixedVec3 position) noexcept;
  [[nodiscard]] bool move_bot(std::uint32_t handle, math::FixedVec3 position,
                              math::Fixed yaw) noexcept;
  [[nodiscard]] const scene::World& scene_world() const noexcept;
  // Mesh keys interned by the scene world, so a renderer can resolve each
  // entity's mesh handle to the file that backs it.
  [[nodiscard]] const scene::AssetTable& assets() const noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace poko::shell
