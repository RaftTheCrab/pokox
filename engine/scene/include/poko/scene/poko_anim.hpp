#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::scene {

// Spec 26 / Track 5: PokoAnim deterministic runtime — fixed-point tick times,
// joint pose evaluation, named `@on(AnimEvent)` markers, crossfade blending,
// flat-table AnimStateMachine, and GPU bone-matrix palette generation.

struct AnimTransform {
  std::array<float, 3> translation{0.0f, 0.0f, 0.0f};
  std::array<float, 4> rotation_xyzw{0.0f, 0.0f, 0.0f, 1.0f};
  std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
};

struct AnimKeyframe {
  std::uint32_t tick_q16 = 0;  // fixed-point tick index (Q16.16)
  std::uint16_t joint_index = 0;
  AnimTransform local{};
};

struct AnimEventMarker {
  std::uint32_t tick_q16 = 0;
  std::string name;
};

struct PokoAnimClip {
  std::string name;
  std::uint32_t duration_q16 = 0;
  std::uint16_t joint_count = 0;
  bool loop = true;
  std::vector<AnimKeyframe> keyframes;   // sorted by tick_q16
  std::vector<AnimEventMarker> markers;  // sorted by tick_q16
};

struct SkeletonJoint {
  std::int16_t parent = -1;
  AnimTransform bind_local{};
  std::array<float, 16> inverse_bind_matrix{
      1, 0, 0, 0,
      0, 1, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 1};
};

// Evaluates `clip` at `tick_q16` into `out_local_poses` (resized to clip.joint_count)
// and appends any markers crossed between `prev_tick_q16` and `tick_q16` (wrap-aware).
void evaluate_anim_clip(const PokoAnimClip& clip,
                        std::uint32_t prev_tick_q16,
                        std::uint32_t tick_q16,
                        std::vector<AnimTransform>& out_local_poses,
                        std::vector<std::string>& out_fired_events);

// Crossfades two pose arrays by `alpha` in [0, 1].
void blend_poses(std::span<const AnimTransform> a,
                 std::span<const AnimTransform> b,
                 float alpha,
                 std::vector<AnimTransform>& out);

// Computes GPU skinning bone matrices (model * inverse_bind) in parent-before-child order.
void build_skin_palette(std::span<const SkeletonJoint> skeleton,
                        std::span<const AnimTransform> local_poses,
                        std::vector<std::array<float, 16>>& out_matrices);

// Flat-table deterministic animation state machine (spec 26).
enum class AnimParamOp : std::uint8_t {
  bool_true = 0,
  bool_false = 1,
  float_greater = 2,
  float_less = 3,
  int_equal = 4,
};

struct AnimTransitionRule {
  std::uint32_t from_state = 0;
  std::uint32_t to_state = 0;
  std::string param_name;
  AnimParamOp op = AnimParamOp::bool_true;
  float float_threshold = 0.0f;
  std::int32_t int_value = 0;
  std::uint32_t blend_duration_q16 = 0;
};

class AnimStateMachine {
 public:
  std::uint32_t add_state(PokoAnimClip clip);
  void add_transition(AnimTransitionRule rule);

  void set_bool(std::string_view name, bool v);
  void set_float(std::string_view name, float v);
  void set_int(std::string_view name, std::int32_t v);

  void step(std::uint32_t dt_q16,
            std::vector<AnimTransform>& out_poses,
            std::vector<std::string>& out_events);

  [[nodiscard]] std::uint32_t current_state() const noexcept { return current_state_; }
  [[nodiscard]] bool is_blending() const noexcept { return blending_; }

 private:
  [[nodiscard]] bool condition_met(const AnimTransitionRule& r) const;

  std::vector<PokoAnimClip> states_;
  std::vector<AnimTransitionRule> transitions_;
  std::unordered_map<std::string, bool> bool_params_;
  std::unordered_map<std::string, float> float_params_;
  std::unordered_map<std::string, std::int32_t> int_params_;

  std::uint32_t current_state_ = 0;
  std::uint32_t current_tick_q16_ = 0;

  bool blending_ = false;
  std::uint32_t prev_state_ = 0;
  std::uint32_t prev_tick_q16_ = 0;
  std::uint32_t blend_elapsed_q16_ = 0;
  std::uint32_t blend_total_q16_ = 0;
};

}  // namespace poko::scene
