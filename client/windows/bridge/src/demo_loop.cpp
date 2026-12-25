#include "poko/shell/demo_loop.hpp"

#include "poko/physics/character_body.hpp"

#include "poko/mute/declaration.hpp"
#include "poko/mute/emit.hpp"
#include "poko/mute/lower.hpp"
#include "poko/mute/register_vm.hpp"
#include "poko/mute/state.hpp"
#include "poko/shell/world_projection.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace poko::shell {
namespace {

constexpr std::uint32_t kStaticTag = 1;
constexpr std::uint32_t kPlayerTag = 2;
constexpr std::uint32_t kGoalTag = 4;
constexpr std::uint32_t kHazardTag = 8;

// Scripted movement: 0.05 m per tick, 8 m either side of the origin.
constexpr std::int32_t kStepRaw = 3277;
// P2: the interactive walk runs the shared CharacterBody at the 60 Hz client
// tick, so the host's 30 Hz authority step and this prediction resolve the
// same movement request to the same centimetre position.
constexpr std::int32_t kTickRaw = 1092;  // 1/60 s in Q16.16
constexpr std::int32_t kArenaHalfRaw = 8 * 65536;
constexpr std::int64_t kArenaHalfCm = 800;
constexpr std::uint32_t kLegTicks = 160;

// The register file window the caller stages arguments in.
constexpr std::size_t kCallArgBase = 224;
constexpr std::size_t kTickBudget = 100'000;

std::uint32_t scene_tag(std::string_view name) {
  if (name == "player") return kPlayerTag;
  if (name == "goal_pad") return kGoalTag;
  if (name.starts_with("pillar")) return kHazardTag;
  return kStaticTag;
}

const scene::Entity* find_entity(const scene::Document& document, std::uint32_t id) {
  for (const scene::Entity& entity : document.entities) {
    if (entity.id == id) return &entity;
  }
  return nullptr;
}

std::int32_t scripted_z(std::uint32_t tick) {
  const std::uint32_t leg = tick % (2 * kLegTicks);
  if (leg <= kLegTicks) {
    return static_cast<std::int32_t>(-kArenaHalfRaw +
                                     static_cast<std::int64_t>(leg) * kStepRaw);
  }
  return static_cast<std::int32_t>(kArenaHalfRaw -
                                   static_cast<std::int64_t>(leg - kLegTicks) * kStepRaw);
}

// The interactive walk stays inside the same 16 m square the scripted path
// sweeps, so a demo player can never leave the arena the rule draws.
std::int64_t clamp_arena_cm(std::int64_t value) {
  if (value > kArenaHalfCm) return kArenaHalfCm;
  if (value < -kArenaHalfCm) return -kArenaHalfCm;
  return value;
}

std::int64_t round_cm(math::Fixed value) noexcept {
  const std::int64_t raw = value.raw();
  return raw >= 0 ? (raw + 32768) / 65536 : -((-raw + 32768) / 65536);
}

std::int64_t cm_from_metres(math::Fixed metres) noexcept {
  const std::int64_t num = static_cast<std::int64_t>(metres.raw()) * 100;
  return num >= 0 ? (num + 32768) / 65536 : -((-num + 32768) / 65536);
}

math::Fixed metres_from_cm(std::int64_t cm) noexcept {
  const std::int64_t num = cm * 65536;
  const std::int64_t raw = num >= 0 ? (num + 50) / 100 : -((-num + 50) / 100);
  return math::Fixed::from_raw(static_cast<std::int32_t>(raw));
}

std::string_view vm_error_name(mute::VmErrorCode code) {
  using mute::VmErrorCode;
  switch (code) {
    case VmErrorCode::invalid_bytecode: return "invalid bytecode";
    case VmErrorCode::invalid_budget: return "invalid budget";
    case VmErrorCode::budget_exceeded: return "budget exceeded";
    case VmErrorCode::overflow: return "overflow";
    case VmErrorCode::divide_by_zero: return "divide by zero";
    case VmErrorCode::no_return: return "no return";
    case VmErrorCode::unknown_hostcall: return "unknown hostcall";
    case VmErrorCode::hostcall_signature: return "hostcall signature";
    case VmErrorCode::capability_denied: return "capability denied";
    case VmErrorCode::hostcall_failed: return "hostcall failed";
    case VmErrorCode::call_depth_exceeded: return "call depth exceeded";
    case VmErrorCode::hostcall_quota: return "hostcall quota";
    case VmErrorCode::unknown_function: return "unknown function";
  }
  return "unknown";
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
}

}  // namespace

struct DemoLoop::Impl {
  scene::Document document;
  scene::AssetTable assets;
  scene::World world;
  WorldProjection projection;
  mute::WorldHostContext script;
  // MUT-45: one host-owned viewport camera a rule may re-aim. Its aim is
  // presentation, so it stays out of hash_tick.
  mute::CameraHostContext camera;
  std::uint32_t camera_handle = mute::kCameraInvalidHandle;
  mute::HostcallTable table;
  mute::EmitResult emitted;
  mute::VmModule module;
  mute::VmEnvironment environment;
  std::vector<std::uint32_t> capabilities;
  std::uint32_t entry = 0;
  std::uint32_t player = mute::kWorldInvalidHandle;
  std::uint32_t tick = 0;
  std::int32_t score = 0;
  bool open = false;
  bool interactive = false;
  bool input_seeded = false;
  math::Fixed input_x = math::Fixed::zero();
  math::Fixed input_z = math::Fixed::zero();
  math::Fixed player_x = math::Fixed::zero();
  math::Fixed player_z = math::Fixed::zero();
  // P2/P3: the client's own capsule prediction and the scene's goal pad.
  physics::CharacterBody body = physics::CharacterBody(physics::arena_demo_rules());
  std::int64_t body_x_cm = 0;
  std::int64_t body_z_cm = 0;
  bool body_seeded = false;
  std::int64_t pad_x_cm = 0;
  std::int64_t pad_z_cm = 0;
  bool has_pad = false;

  std::uint64_t hash_tick(std::int32_t points, std::size_t applied) const {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(512);
    put_u32(bytes, tick);
    put_u32(bytes, static_cast<std::uint32_t>(points));
    put_u32(bytes, static_cast<std::uint32_t>(score));
    put_u32(bytes, static_cast<std::uint32_t>(applied));

    const std::vector<std::uint32_t> handles = mute::world_query(script, 0);
    put_u32(bytes, static_cast<std::uint32_t>(handles.size()));
    for (const std::uint32_t handle : handles) {
      const mute::WorldEntity* entity = mute::world_find(script, handle);
      if (entity == nullptr) continue;
      put_u32(bytes, handle);
      put_u32(bytes, entity->tag_mask);
      put_u32(bytes, static_cast<std::uint32_t>(entity->position.x.raw()));
      put_u32(bytes, static_cast<std::uint32_t>(entity->position.y.raw()));
      put_u32(bytes, static_cast<std::uint32_t>(entity->position.z.raw()));
      put_u32(bytes, static_cast<std::uint32_t>(entity->yaw.raw()));
    }

    const std::size_t count = world.entity_count();
    put_u32(bytes, static_cast<std::uint32_t>(count));
    for (std::size_t index = 0; index < count; ++index) {
      const scene::WorldTransform pose = projection.pose(world, index, script);
      put_u32(bytes, static_cast<std::uint32_t>(pose.translation.x.raw()));
      put_u32(bytes, static_cast<std::uint32_t>(pose.translation.y.raw()));
      put_u32(bytes, static_cast<std::uint32_t>(pose.translation.z.raw()));
      for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
          put_u32(bytes,
                  static_cast<std::uint32_t>(pose.rotation.m[row][column].raw()));
        }
      }
    }
    return mute::xxhash64(bytes);
  }
};

DemoLoop::DemoLoop() : impl_(std::make_unique<Impl>()) {}
DemoLoop::~DemoLoop() = default;
DemoLoop::DemoLoop(DemoLoop&&) noexcept = default;
DemoLoop& DemoLoop::operator=(DemoLoop&&) noexcept = default;

bool DemoLoop::open(std::string_view pkx_bytes, std::string_view rule_name,
                    std::string_view rule_source, std::string* out_error) {
  impl_ = std::make_unique<Impl>();
  Impl& s = *impl_;
  const auto fail = [this](std::string* error, std::string message) {
    impl_ = std::make_unique<Impl>();
    *error = std::move(message);
    return false;
  };

  scene::Loaded loaded = scene::load(pkx_bytes);
  if (loaded.error) {
    return fail(out_error, "scene: " + loaded.detail);
  }
  s.document = std::move(loaded.document);

  const scene::Entity* root = find_entity(s.document, s.document.root);
  if (root == nullptr || !root->rule.has_value() ||
      std::string_view(*root->rule) != rule_name) {
    return fail(out_error,
                "scene: root entity does not name rule '" + std::string(rule_name) + "'");
  }

  scene::BuiltWorld built = scene::World::build(s.document, s.assets);
  if (built.error) {
    return fail(out_error, "world: " + built.detail);
  }
  s.world = std::move(built.world);

  // One script entity per scene entity, at the scene's world transform, so the
  // rule and the renderer see the same positions; the binding is what routes a
  // rule's transform back onto the scene entity the renderer draws.
  for (std::size_t index = 0; index < s.world.entity_count(); ++index) {
    const scene::EntityView& view = s.world.at(index);
    const scene::Entity* entity = find_entity(s.document, view.id);
    const std::uint32_t tag =
        entity == nullptr ? kStaticTag : scene_tag(entity->name);
    const scene::WorldTransform& pose = s.world.world_transform(index);
    const std::uint32_t handle =
        mute::world_spawn(s.script, tag, pose.translation, math::Fixed::zero());
    if (handle != mute::kWorldInvalidHandle) s.projection.bind(handle, view.id);
  }
  s.player = mute::world_spawn(
      s.script, kPlayerTag,
      math::FixedVec3{math::Fixed::zero(), math::Fixed::zero(),
                      math::Fixed::from_raw(-kArenaHalfRaw)},
      math::Fixed::zero());
  if (s.player == mute::kWorldInvalidHandle) {
    return fail(out_error, "world: player spawn rejected");
  }
  // P3: the scene's goal pad is where the shared rules apply their impulse.
  for (const std::uint32_t handle : mute::world_query(s.script, kGoalTag)) {
    if (const mute::WorldEntity* entity = mute::world_find(s.script, handle)) {
      s.pad_x_cm = cm_from_metres(entity->position.x);
      s.pad_z_cm = cm_from_metres(entity->position.z);
      s.has_pad = true;
      break;
    }
  }

  const mute::DeclarationResult parsed = mute::parse_declarations(rule_source);
  const auto* ast = std::get_if<mute::DeclarationAst>(&parsed);
  if (ast == nullptr) {
    std::string where;
    const auto describe_byte = [&where](const auto& d) {
      where = " at byte " + std::to_string(d.position.byte);
    };
    const auto describe_code = [&where](const auto& d) {
      where = std::string(mute::name(d.code)) + " at byte " +
              std::to_string(d.position.byte);
    };
    if (const auto* diagnostic = std::get_if<mute::Diagnostic>(&parsed)) {
      describe_byte(*diagnostic);
    } else if (const auto* parse_diagnostic =
                   std::get_if<mute::ParseDiagnostic>(&parsed)) {
      describe_byte(*parse_diagnostic);
    } else if (const auto* statement_diagnostic =
                   std::get_if<mute::StatementDiagnostic>(&parsed)) {
      describe_byte(*statement_diagnostic);
    } else if (const auto* declaration_diagnostic =
                   std::get_if<mute::DeclarationDiagnostic>(&parsed)) {
      describe_code(*declaration_diagnostic);
    }
    return fail(out_error, "rule: does not parse" + where);
  }
  mute::LowerModuleResult lowered = mute::lower_module(*ast);
  if (!lowered.ok()) {
    return fail(out_error, "rule: does not lower");
  }
  bool found = false;
  for (std::size_t index = 0; index < lowered.module.functions.size(); ++index) {
    if (lowered.module.functions[index].name == "tick") {
      s.entry = static_cast<std::uint32_t>(index);
      found = true;
    }
  }
  if (!found) {
    return fail(out_error, "rule: no tick function");
  }
  mute::EmitResult emitted = mute::emit_bytecode(lowered.module);
  if (!emitted.ok()) {
    return fail(out_error, "rule: does not emit");
  }
  s.emitted = std::move(emitted);
  s.capabilities.assign(s.emitted.functions.size(), 0x3FFu);
  s.module.functions = s.emitted.functions;
  s.module.capabilities = s.capabilities;

  for (const mute::HostcallDef& def : mute::world_hostcall_defs(s.script)) {
    if (s.table.add(def) != mute::HostcallTable::AddError::ok) {
      return fail(out_error, "rule: hostcall registration failed");
    }
  }
  s.environment.hostcalls = &s.table;
  s.environment.capabilities =
      mute::capability_replicate | mute::capability_spawn | mute::capability_ui;

  // The viewport camera the windowed shell draws through. A rule can re-aim it
  // but cannot open or close one, so the camera set stays the host's.
  s.camera_handle = mute::camera_open(
      s.camera, mute::CameraView{math::Fixed::from_raw(kDemoViewYawRaw),
                                 math::Fixed::from_raw(kDemoViewPitchRaw),
                                 math::Fixed::from_raw(kDemoFollowDistanceRaw),
                                 math::FixedVec3{math::Fixed::zero(),
                                                 math::Fixed::from_raw(kDemoFollowHeightRaw),
                                                 math::Fixed::from_raw(-kArenaHalfRaw)}});
  if (s.camera_handle == mute::kCameraInvalidHandle) {
    return fail(out_error, "loop: camera slot unavailable");
  }
  for (const mute::HostcallDef& def : mute::camera_hostcall_defs(s.camera)) {
    if (s.table.add(def) != mute::HostcallTable::AddError::ok) {
      return fail(out_error, "rule: hostcall registration failed");
    }
  }

  s.open = true;
  return true;
}

std::optional<std::uint64_t> DemoLoop::tick(std::string* out_error) {
  Impl& s = *impl_;
  if (!s.open) {
    *out_error = "loop is not open";
    return std::nullopt;
  }

  math::Fixed player_x = math::Fixed::zero();
  math::Fixed player_z = math::Fixed::from_raw(scripted_z(s.tick));
  if (s.interactive) {
    if (!s.input_seeded) {
      // The first input starts from wherever the scripted path left the player.
      s.player_x = math::Fixed::zero();
      s.player_z = player_z;
      s.body_seeded = false;
      s.input_seeded = true;
    }
    const mute::CameraSlot* slot = mute::camera_find(s.camera, s.camera_handle);
    const math::Fixed yaw = slot != nullptr ? slot->view.yaw : math::Fixed::zero();
    const math::Fixed cos_yaw = math::cos(yaw);
    const math::Fixed sin_yaw = math::sin(yaw);
    math::Fixed ix = s.input_x;
    math::Fixed iz = s.input_z;
    const math::Fixed length = math::sqrt(ix * ix + iz * iz);
    if (length > math::Fixed::one()) {
      const auto inverse = math::divide(math::Fixed::one(), length);
      if (inverse.has_value()) {
        ix = ix * *inverse;
        iz = iz * *inverse;
      }
    }
    // P2: walk on the shared CharacterBody (the host's exact capsule step, in
    // centimetres) rather than gliding the transform. P3: the step also
    // applies the shared rule-pack dynamics (hazard pushback, goal-pad impulse).
    const std::int64_t cur_x_cm = s.body_seeded ? s.body_x_cm : cm_from_metres(s.player_x);
    const std::int64_t cur_z_cm = s.body_seeded ? s.body_z_cm : cm_from_metres(s.player_z);
    const math::Fixed dir_x = ix * cos_yaw - iz * sin_yaw;
    const math::Fixed dir_z = ix * -sin_yaw - iz * cos_yaw;
    const math::Fixed dt = math::Fixed::from_raw(kTickRaw);
    const math::Fixed stride =
        math::Fixed::from_int(s.body.rules().move_speed_cm_per_sec) * dt;
    const math::Fixed cur_x_f = math::Fixed::from_int(static_cast<std::int32_t>(cur_x_cm));
    const math::Fixed cur_z_f = math::Fixed::from_int(static_cast<std::int32_t>(cur_z_cm));
    const std::int64_t wish_x_cm = clamp_arena_cm(round_cm(cur_x_f + dir_x * stride));
    const std::int64_t wish_z_cm = clamp_arena_cm(round_cm(cur_z_f + dir_z * stride));
    physics::CharacterBody::StepResult resolved;
    const bool stepped =
        s.has_pad ? s.body.step(cur_x_cm, cur_z_cm, wish_x_cm, wish_z_cm, dt, /*jump=*/false,
                                s.pad_x_cm, s.pad_z_cm, &resolved)
                  : s.body.step(cur_x_cm, cur_z_cm, wish_x_cm, wish_z_cm, dt, /*jump=*/false,
                                &resolved);
    if (stepped) {
      s.body_x_cm = resolved.x_cm;
      s.body_z_cm = resolved.z_cm;
      s.body_seeded = true;
      s.player_x = metres_from_cm(s.body_x_cm);
      s.player_z = metres_from_cm(s.body_z_cm);
      player_x = s.player_x;
      player_z = s.player_z;
    }
  }

  (void)mute::world_write_transform(
      s.script, s.player, math::FixedVec3{player_x, math::Fixed::zero(), player_z},
      math::Fixed::zero());

  std::array<std::int32_t, 256> registers{};
  registers[kCallArgBase] = static_cast<std::int32_t>(s.tick);
  const mute::VmResult result = mute::run_register_module(
      s.module, s.entry, registers, kTickBudget, &s.environment);
  const std::int32_t points = std::get_if<std::int32_t>(&result) != nullptr
                                  ? std::get<std::int32_t>(result)
                                  : 0;
  if (const auto* error = std::get_if<mute::VmError>(&result); error != nullptr) {
    *out_error = "rule trap at pc " + std::to_string(error->pc) + ": " +
                 std::string(vm_error_name(error->code));
    return std::nullopt;
  }

  mute::WorldDelta delta;
  const std::size_t applied = mute::world_flush(s.script, &delta);
  (void)delta;

  // Camera aim lands here too, in submission order, and is deliberately absent
  // from the hash: re-aiming the camera changes what is drawn, never what is
  // simulated.
  (void)mute::camera_flush(s.camera);

  s.score += points;
  const std::uint64_t hash = s.hash_tick(points, applied);
  ++s.tick;
  return hash;
}

bool DemoLoop::is_open() const noexcept { return impl_ != nullptr && impl_->open; }
std::uint32_t DemoLoop::tick_index() const noexcept { return impl_->tick; }
std::int32_t DemoLoop::score() const noexcept { return impl_->score; }
const mute::WorldHostContext& DemoLoop::world() const noexcept { return impl_->script; }
const mute::CameraHostContext& DemoLoop::cameras() const noexcept { return impl_->camera; }
std::optional<mute::CameraView> DemoLoop::camera() const noexcept {
  const mute::CameraSlot* slot = mute::camera_find(impl_->camera, impl_->camera_handle);
  if (slot == nullptr) return std::nullopt;
  return slot->view;
}

bool DemoLoop::set_camera_aim(const mute::CameraView& view) noexcept {
  if (!is_open()) return false;
  return mute::camera_write_view(impl_->camera, impl_->camera_handle, view);
}

bool DemoLoop::set_player_input(math::Fixed x, math::Fixed z) noexcept {
  if (!is_open()) return false;
  impl_->interactive = true;
  impl_->input_x = x;
  impl_->input_z = z;
  return true;
}

void DemoLoop::clear_player_input() noexcept {
  if (!is_open()) return;
  impl_->interactive = false;
  impl_->input_seeded = false;
  impl_->body_seeded = false;
  impl_->input_x = math::Fixed::zero();
  impl_->input_z = math::Fixed::zero();
}

bool DemoLoop::has_player_input() const noexcept {
  return impl_ != nullptr && impl_->interactive;
}

std::uint32_t DemoLoop::spawn_bot(math::FixedVec3 position) noexcept {
  if (!is_open()) return mute::kWorldInvalidHandle;
  return mute::world_spawn(impl_->script, kPlayerTag, position, math::Fixed::zero());
}

bool DemoLoop::move_bot(std::uint32_t handle, math::FixedVec3 position,
                        math::Fixed yaw) noexcept {
  if (!is_open() || handle == mute::kWorldInvalidHandle) return false;
  return mute::world_write_transform(impl_->script, handle, position, yaw);
}

const scene::World& DemoLoop::scene_world() const noexcept { return impl_->world; }

const scene::AssetTable& DemoLoop::assets() const noexcept { return impl_->assets; }

}  // namespace poko::shell
