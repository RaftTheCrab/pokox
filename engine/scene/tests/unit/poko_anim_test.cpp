#include "poko/scene/poko_anim.hpp"
#include "poko/animation/procedural_pose.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::scene;

  PokoAnimClip clip;
  clip.name = "walk";
  clip.duration_q16 = 65536 * 2;  // 2 ticks
  clip.joint_count = 2;
  clip.keyframes = {
      {0, 0, AnimTransform{{0.0f, 0.0f, 0.0f}, {0, 0, 0, 1}, {1, 1, 1}}},
      {65536 * 2, 0, AnimTransform{{2.0f, 0.0f, 0.0f}, {0, 0, 0, 1}, {1, 1, 1}}},
      {0, 1, AnimTransform{{0.0f, 1.0f, 0.0f}, {0, 0, 0, 1}, {1, 1, 1}}},
  };
  clip.markers = {{65536, "footstep_left"}};

  std::vector<AnimTransform> poses;
  std::vector<std::string> events;
  evaluate_anim_clip(clip, 0, 65536, poses, events);
  CHECK(poses.size() == 2);
  CHECK(std::fabs(poses[0].translation[0] - 1.0f) < 1e-4f);
  CHECK(events.size() == 1 && events[0] == "footstep_left");

  // Build hierarchical GPU skinning palette (joint 1 child of joint 0).
  std::vector<SkeletonJoint> skel(2);
  skel[0].parent = -1;
  skel[1].parent = 0;
  std::vector<std::array<float, 16>> palette;
  build_skin_palette(skel, poses, palette);
  CHECK(palette.size() == 2);
  CHECK(std::fabs(palette[1][12] - 1.0f) < 1e-4f);  // inherited X translation from parent
  CHECK(std::fabs(palette[1][13] - 1.0f) < 1e-4f);  // own Y translation

  // Wrap-around marker test on looping clip.
  std::vector<AnimTransform> wrap_poses;
  std::vector<std::string> wrap_events;
  evaluate_anim_clip(clip, 65536 * 2 - 100, 65536 + 100, wrap_poses, wrap_events);
  CHECK(wrap_events.size() == 1 && wrap_events[0] == "footstep_left");

  // AnimStateMachine transition + crossfade blending.
  PokoAnimClip idle;
  idle.name = "idle";
  idle.duration_q16 = 65536;
  idle.joint_count = 1;
  idle.keyframes = {{0, 0, AnimTransform{{0.0f, 0.0f, 0.0f}, {0, 0, 0, 1}, {1, 1, 1}}}};

  PokoAnimClip run;
  run.name = "run";
  run.duration_q16 = 65536;
  run.joint_count = 1;
  run.keyframes = {{0, 0, AnimTransform{{4.0f, 0.0f, 0.0f}, {0, 0, 0, 1}, {1, 1, 1}}}};

  AnimStateMachine sm;
  const auto s_idle = sm.add_state(idle);
  const auto s_run = sm.add_state(run);
  sm.add_transition({s_idle, s_run, "speed", AnimParamOp::float_greater, 0.5f, 0, 65536});
  sm.set_float("speed", 1.0f);

  std::vector<AnimTransform> sm_poses;
  std::vector<std::string> sm_events;
  sm.step(32768, sm_poses, sm_events);  // halfway through 1-tick blend
  CHECK(sm.current_state() == s_run);
  CHECK(sm.is_blending());
  CHECK(std::fabs(sm_poses[0].translation[0] - 2.0f) < 1e-3f);
  sm.step(32768, sm_poses, sm_events);  // blend complete
  CHECK(!sm.is_blending());
  CHECK(std::fabs(sm_poses[0].translation[0] - 4.0f) < 1e-3f);

  // R7: procedural v1 character pose (Idle / Walk / Celebrate), presentation-only.
  {
    using namespace poko::animation;
    CHECK(select_procedural_state(0.0f, false) == ProceduralState::idle);
    CHECK(select_procedural_state(1.0f, false) == ProceduralState::walk);
    CHECK(select_procedural_state(0.0f, true) == ProceduralState::celebrate);

    ProceduralPoseConfig cfg;
    const ProceduralPose idle = evaluate_procedural_pose(ProceduralState::idle, 0.0f, 1.0, cfg);
    CHECK(std::fabs(idle.bob_meters) <= cfg.bob_amplitude * 0.2f + 1e-6f);
    CHECK(idle.yaw_sway == 0.0f);

    // Quarter cycle: |sin| = 1, full stride.
    const double quarter = 1.0 / (4.0 * cfg.step_hz);
    const ProceduralPose full =
        evaluate_procedural_pose(ProceduralState::walk, cfg.walk_speed_mps, quarter, cfg);
    CHECK(std::fabs(full.bob_meters - cfg.bob_amplitude) < 1e-4f);
    CHECK(std::fabs(full.yaw_sway - cfg.sway_radians) < 1e-4f);
    const ProceduralPose still = evaluate_procedural_pose(ProceduralState::walk, 0.0f, quarter, cfg);
    CHECK(std::fabs(still.bob_meters) < 1e-6f);
    const ProceduralPose half =
        evaluate_procedural_pose(ProceduralState::walk, cfg.walk_speed_mps * 0.5f, quarter, cfg);
    CHECK(std::fabs(half.bob_meters - cfg.bob_amplitude * 0.5f) < 1e-4f);

    const ProceduralPose hop = evaluate_procedural_pose(
        ProceduralState::celebrate, 0.0f, 1.0 / (4.0 * 1.5), cfg);
    CHECK(std::fabs(hop.bob_meters - cfg.celebrate_hop) < 1e-4f);
  }

  return g_failures == 0 ? 0 : 1;
}
