// MUT-45: camera hostcalls — host-owned cameras, generation-checked handles,
// deferred aim changes and the Ui capability split.
#include "poko/mute/stdlib_camera.hpp"

#include "poko/mute/declaration.hpp"
#include "poko/mute/emit.hpp"
#include "poko/mute/lower.hpp"
#include "poko/mute/register_vm.hpp"

#include <array>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

namespace poko::mute {
namespace {
int failures = 0;
#define CHECK(cond)                                                \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);  \
      ++failures;                                                   \
    }                                                               \
  } while (0)

math::Fixed raw(std::int32_t v) { return math::Fixed::from_raw(v); }

bool failed(const HostcallResult& r) {
  return std::holds_alternative<HostcallError>(r) &&
         std::get<HostcallError>(r).code == HostcallErrorCode::failed;
}

std::int32_t integer(const HostcallResult& r) {
  return std::holds_alternative<std::int32_t>(r) ? std::get<std::int32_t>(r) : -1;
}

const HostcallDef* def_for(const std::vector<HostcallDef>& defs, CameraHostcall id) {
  for (const HostcallDef& def : defs)
    if (def.id == static_cast<std::uint32_t>(id)) return &def;
  return nullptr;
}

CameraView view_at(std::int32_t yaw, std::int32_t pitch, std::int32_t distance,
                   std::int32_t tx, std::int32_t ty, std::int32_t tz) {
  return CameraView{raw(yaw), raw(pitch), raw(distance),
                    math::FixedVec3{raw(tx), raw(ty), raw(tz)}};
}
}  // namespace

int test_camera_handles_and_slots() {
  // Same layout as MUT-43 handles: slot 0 generation 1 is 0x00010001, and 0 is
  // never issued.
  {
    CHECK(make_camera_handle(0, 1) == 0x00010001u);
    CHECK(make_camera_handle(1, 1) == 0x00010002u);
    CHECK(make_camera_handle(0, 2) == 0x00020001u);
    CHECK(make_camera_handle(0, 0) == kCameraInvalidHandle);
    CHECK(make_camera_handle(kCameraMaxCameras, 1) == kCameraInvalidHandle);
    std::uint32_t slot = 99;
    std::uint32_t generation = 99;
    CHECK(decode_camera_handle(0x00010001u, &slot, &generation));
    CHECK(slot == 0 && generation == 1);
    CHECK(!decode_camera_handle(kCameraInvalidHandle, &slot, &generation));
    CHECK(!decode_camera_handle(0x00020000u, &slot, &generation));  // slot bits zero
  }

  CameraHostContext ctx;
  CHECK(camera_count(ctx) == 0);
  CHECK(camera_query(ctx).empty());

  const std::uint32_t view = camera_open(ctx, view_at(0, 0, 3 << 16, 0, 1 << 16, 0));
  CHECK(view == 0x00010001u);
  CHECK(camera_count(ctx) == 1);
  CHECK(camera_query(ctx) == std::vector<std::uint32_t>{view});
  {
    const CameraSlot* camera = camera_find(ctx, view);
    CHECK(camera != nullptr);
    if (camera != nullptr) {
      CHECK(camera->view.distance.raw() == 196608);
      CHECK(camera->view.target.y.raw() == 65536);
    }
  }

  // An opened camera is clamped to the aim limits before any script sees it.
  const std::uint32_t steep = camera_open(ctx, view_at(0, 200000, 1, 0, 0, 0));
  const CameraSlot* steep_camera = camera_find(ctx, steep);
  CHECK(steep_camera != nullptr);
  if (steep_camera != nullptr) {
    CHECK(steep_camera->view.pitch.raw() == kCameraMaxPitchRaw);
    CHECK(steep_camera->view.distance.raw() == kCameraMinDistanceRaw);
  }
  CHECK(camera_count(ctx) == 2);

  // A released handle stays dead even after its slot is reused.
  CHECK(camera_close(ctx, view));
  CHECK(camera_find(ctx, view) == nullptr);
  CHECK(!camera_close(ctx, view));
  CHECK(!camera_write_view(ctx, view, view_at(0, 0, 1 << 16, 0, 0, 0)));
  const std::uint32_t reused = camera_open(ctx, view_at(0, 0, 3 << 16, 0, 0, 0));
  CHECK(reused != kCameraInvalidHandle);
  CHECK(reused != view);
  CHECK(camera_count(ctx) == 2);

  // The host caps the number of live cameras; scripts cannot open one at all.
  CameraHostContext full;
  for (std::uint32_t i = 0; i < kCameraMaxCameras; ++i)
    CHECK(camera_open(full, CameraView{}) != kCameraInvalidHandle);
  CHECK(camera_count(full) == kCameraMaxCameras);
  CHECK(camera_open(full, CameraView{}) == kCameraInvalidHandle);

  // A slot at the generation ceiling retires instead of reissuing a handle a
  // script may still hold from an earlier tick.
  CameraHostContext ceiling;
  const std::uint32_t nearly_dead = camera_open(ceiling, CameraView{});
  ceiling.cameras[0].generation = kCameraMaxGeneration;
  const std::uint32_t last = make_camera_handle(0, kCameraMaxGeneration);
  CHECK(camera_close(ceiling, last));
  CHECK(camera_find(ceiling, nearly_dead) == nullptr);
  const std::uint32_t after_ceiling = camera_open(ceiling, CameraView{});
  CHECK(after_ceiling != kCameraInvalidHandle);
  CHECK(after_ceiling != nearly_dead);
  CHECK(after_ceiling != last);
  return failures;
}

int test_camera_deferred_aim() {
  CameraHostContext ctx;
  const std::uint32_t camera = camera_open(ctx, view_at(0, 0, 3 << 16, 0, 0, 0));

  // Queued, not applied: the script and the host see one camera per tick.
  ctx.pending.push_back(CameraCommand{.kind = CameraCommand::Kind::set_view,
                                      .handle = camera,
                                      .view = view_at(1 << 16, 1 << 15, 5 << 16, 1, 2, 3)});
  ctx.pending.push_back(CameraCommand{.kind = CameraCommand::Kind::orbit,
                                      .handle = camera,
                                      .delta_yaw = raw(1 << 14),
                                      .delta_pitch = raw(-(1 << 13))});
  ctx.pending.push_back(
      CameraCommand{.kind = CameraCommand::Kind::zoom, .handle = camera, .delta_distance = raw(-(1 << 20))});
  CHECK(camera_find(ctx, camera)->view.yaw.raw() == 0);
  CHECK(camera_flush(ctx) == 3);
  CHECK(ctx.pending.empty());

  // Submission order: the orbit lands on the view the set_view just wrote, and
  // the zoom is clamped at the minimum distance rather than collapsing to zero.
  const CameraView& aim = camera_find(ctx, camera)->view;
  CHECK(aim.yaw.raw() == 65536 + 16384);
  CHECK(aim.pitch.raw() == 32768 - 8192);
  CHECK(aim.distance.raw() == kCameraMinDistanceRaw);
  CHECK(aim.target.x.raw() == 1);
  CHECK(aim.target.y.raw() == 2);
  CHECK(aim.target.z.raw() == 3);

  // Orbit and zoom clamp at the far limits too.
  ctx.pending.push_back(CameraCommand{.kind = CameraCommand::Kind::orbit,
                                      .handle = camera,
                                      .delta_pitch = raw(kCameraMaxPitchRaw)});
  ctx.pending.push_back(
      CameraCommand{.kind = CameraCommand::Kind::zoom, .handle = camera, .delta_distance = raw(1 << 30)});
  CHECK(camera_flush(ctx) == 2);
  CHECK(camera_find(ctx, camera)->view.pitch.raw() == kCameraMaxPitchRaw);
  CHECK(camera_find(ctx, camera)->view.distance.raw() == kCameraMaxDistanceRaw);

  // A handle retired earlier in the same flush is dropped, not resurrected, and
  // does not count as an applied command.
  const std::uint32_t doomed = camera_open(ctx, CameraView{});
  ctx.pending.push_back(
      CameraCommand{.kind = CameraCommand::Kind::zoom, .handle = doomed, .delta_distance = raw(1)});
  CHECK(camera_close(ctx, doomed));
  ctx.pending.push_back(
      CameraCommand{.kind = CameraCommand::Kind::zoom, .handle = doomed, .delta_distance = raw(1)});
  CHECK(camera_flush(ctx) == 0);

  // An empty buffer is a no-op.
  CHECK(camera_flush(ctx) == 0);
  return failures;
}

int test_camera_hostcalls() {
  CameraHostContext ctx;
  const std::uint32_t first = camera_open(ctx, view_at(0, 0, 3 << 16, 0, 0, 0));
  const std::uint32_t second = camera_open(ctx, view_at(1 << 16, 0, 4 << 16, 0, 0, 0));
  std::vector<HostcallDef> defs = camera_hostcall_defs(ctx);
  CHECK(defs.size() == 6);

  // Every def is a valid registration, needs Ui, and is barred from replay.
  HostcallTable table;
  for (const HostcallDef& def : defs) {
    CHECK(table.add(def) == HostcallTable::AddError::ok);
    CHECK(def.capabilities == capability_ui);
    CHECK(!def.serializable);
    CHECK(def.version == 1);
  }

  const HostcallDef* count = def_for(defs, CameraHostcall::camera_count);
  const HostcallDef* at = def_for(defs, CameraHostcall::camera_at);
  const HostcallDef* view = def_for(defs, CameraHostcall::camera_view);
  const HostcallDef* set_view = def_for(defs, CameraHostcall::camera_set_view);
  const HostcallDef* orbit = def_for(defs, CameraHostcall::camera_orbit);
  const HostcallDef* zoom = def_for(defs, CameraHostcall::camera_zoom);
  CHECK(count && at && view && set_view && orbit && zoom);
  if (!(count && at && view && set_view && orbit && zoom)) return failures;
  CHECK(count->params.empty());
  CHECK(at->params.size() == 1);
  CHECK(view->params.size() == 2);
  CHECK(set_view->params.size() == 7);
  CHECK(orbit->params.size() == 3);
  CHECK(zoom->params.size() == 2);

  const std::array<std::int32_t, 7> no_args{};
  CHECK(integer(count->handler({})) == 2);
  CHECK(failed(count->handler(no_args)));  // wrong arity traps, not a silent ignore

  // camera_at walks the ascending slot order and reports 0 past the end.
  const std::array<std::int32_t, 1> rank0{0};
  const std::array<std::int32_t, 1> rank1{1};
  const std::array<std::int32_t, 1> rank2{2};
  const std::array<std::int32_t, 1> rank_negative{-1};
  CHECK(integer(at->handler(rank0)) == static_cast<std::int32_t>(first));
  CHECK(integer(at->handler(rank1)) == static_cast<std::int32_t>(second));
  CHECK(integer(at->handler(rank2)) == static_cast<std::int32_t>(kCameraInvalidHandle));
  CHECK(failed(at->handler(rank_negative)));

  // camera_view returns raw Q16.16 for the six aim fields.
  const std::array<std::int32_t, 2> distance_field{static_cast<std::int32_t>(second), 2};
  const std::array<std::int32_t, 2> target_y{static_cast<std::int32_t>(second), 4};
  const std::array<std::int32_t, 2> field_too_high{static_cast<std::int32_t>(second), 6};
  CHECK(integer(view->handler(distance_field)) == 4 << 16);
  CHECK(integer(view->handler(target_y)) == 0);
  CHECK(failed(view->handler(field_too_high)));

  // Writes are queued and read back only after the host flushes.
  const std::array<std::int32_t, 7> set{static_cast<std::int32_t>(second), 2 << 16, 0, 9 << 16,
                                        7, 8, 9};
  const std::array<std::int32_t, 3> orbit_args{static_cast<std::int32_t>(second), -(1 << 16), 0};
  const std::array<std::int32_t, 2> zoom_args{static_cast<std::int32_t>(second), -(1 << 16)};
  CHECK(integer(set_view->handler(set)) == 1);
  CHECK(integer(orbit->handler(orbit_args)) == 1);
  CHECK(integer(zoom->handler(zoom_args)) == 1);
  CHECK(ctx.pending.size() == 3);
  CHECK(camera_find(ctx, second)->view.yaw.raw() == 1 << 16);
  CHECK(camera_flush(ctx) == 3);
  const CameraView& aim = camera_find(ctx, second)->view;
  CHECK(aim.yaw.raw() == (2 << 16) - (1 << 16));
  CHECK(aim.distance.raw() == (9 << 16) - (1 << 16));
  CHECK(aim.target.z.raw() == 9);

  // A stale handle fails at the handler instead of queueing for a slot that was
  // reused for another camera.
  CHECK(camera_close(ctx, first));
  const std::array<std::int32_t, 3> stale_orbit{static_cast<std::int32_t>(first), 1, 1};
  CHECK(failed(orbit->handler(stale_orbit)));
  CHECK(ctx.pending.empty());

  // The pending buffer is bounded, and a full buffer fails without queueing.
  CameraHostContext busy;
  const std::uint32_t camera = camera_open(busy, CameraView{});
  std::vector<HostcallDef> busy_defs = camera_hostcall_defs(busy);
  const HostcallDef* busy_zoom = def_for(busy_defs, CameraHostcall::camera_zoom);
  const std::array<std::int32_t, 2> nudge{static_cast<std::int32_t>(camera), 1};
  for (std::uint32_t i = 0; i < kCameraMaxPendingCommands; ++i)
    CHECK(integer(busy_zoom->handler(nudge)) == 1);
  CHECK(busy.pending.size() == kCameraMaxPendingCommands);
  CHECK(failed(busy_zoom->handler(nudge)));
  CHECK(busy.pending.size() == kCameraMaxPendingCommands);
  return failures;
}

// A rule names the camera surface with `host` declarations and re-aims the
// viewport camera; the host sees the change only at the tick boundary.
int test_camera_script_binding() {
  CameraHostContext ctx;
  const std::uint32_t camera = camera_open(ctx, view_at(0, 0, 3 << 16, 0, 1 << 16, 0));
  HostcallTable table;
  for (const auto& def : camera_hostcall_defs(ctx)) CHECK(table.add(def) == HostcallTable::AddError::ok);

  const std::string src =
      "host 137 camera_count() -> i32\n"
      "host 139 camera_view(handle: i32, field: i32) -> i32\n"
      "host 140 camera_set_view(handle: i32, yaw: i32, pitch: i32, distance: i32, target_x: i32, target_y: i32, target_z: i32) -> i32\n"
      "host 141 camera_orbit(handle: i32, delta_yaw: i32, delta_pitch: i32) -> i32\n"
      "fn orbit_once() -> i32 {\n"
      "  if camera_count() == 0 { return -1; }\n"
      "  let h = 65537;\n"
      "  camera_orbit(h, 32768, 0);\n"
      "  camera_set_view(h, 65536, 0, 196608, 0, 0, 0);\n"
      "  return 1;\n"
      "}\n"
      "fn read_yaw() -> i32 {\n"
      "  let h = 65537;\n"
      "  if h == 0 { return -2; }\n"
      "  return camera_view(h, 0);\n"
      "}\n";

  auto parsed = parse_declarations(src);
  const auto* ast = std::get_if<DeclarationAst>(&parsed);
  CHECK(ast != nullptr);
  if (ast == nullptr) return failures;

  auto lowered = lower_module(*ast);
  for (const auto& d : lowered.diagnostics) std::fprintf(stderr, "lower: %s\n", d.detail.c_str());
  CHECK(lowered.ok());
  CHECK(lowered.module.hostcalls.size() == 4);
  CHECK(lowered.module.functions.size() == 2);
  if (!lowered.ok() || lowered.module.functions.size() != 2) return failures;

  auto ver = verify(lowered.module);
  CHECK(ver.ok());
  auto emitted = emit_bytecode(lowered.module);
  CHECK(emitted.ok());
  if (!emitted.ok() || emitted.functions.size() != 2) return failures;

  VmEnvironment env;
  env.capabilities = capability_all;
  env.hostcalls = &table;
  const VmModule module{emitted.functions, emitted.capabilities};

  auto queued = run_register_module(module, 0, {}, 100'000, &env);
  CHECK(std::holds_alternative<std::int32_t>(queued) &&
        std::get<std::int32_t>(queued) == 1);
  CHECK(ctx.pending.size() == 2);
  // The script cannot see its own queued aim: reads show the tick's camera.
  auto before_flush = run_register_module(module, 1, {}, 100'000, &env);
  CHECK(std::holds_alternative<std::int32_t>(before_flush) &&
        std::get<std::int32_t>(before_flush) == 0);
  CHECK(camera_flush(ctx) == 2);
  auto after_flush = run_register_module(module, 1, {}, 100'000, &env);
  CHECK(std::holds_alternative<std::int32_t>(after_flush) &&
        std::get<std::int32_t>(after_flush) == 65536);
  CHECK(camera_find(ctx, camera)->view.yaw.raw() == 65536);
  CHECK(camera_find(ctx, camera)->view.distance.raw() == 196608);

  // Without the Ui grant the same rule traps before dispatch and changes nothing.
  VmEnvironment denied;
  denied.capabilities = capability_all & ~capability_ui;
  denied.hostcalls = &table;
  auto trapped = run_register_module(module, 0, {}, 100'000, &denied);
  CHECK(std::holds_alternative<VmError>(trapped));
  CHECK(std::holds_alternative<VmError>(trapped) &&
        std::get<VmError>(trapped).code == VmErrorCode::capability_denied);
  CHECK(ctx.pending.empty());
  return failures;
}

}  // namespace poko::mute

int main() {
  return poko::mute::test_camera_handles_and_slots() + poko::mute::test_camera_deferred_aim() +
         poko::mute::test_camera_hostcalls() + poko::mute::test_camera_script_binding();
}
