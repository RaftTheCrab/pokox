#include "poko/scene/poko_anim.hpp"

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

  return g_failures == 0 ? 0 : 1;
}
