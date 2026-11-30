// MUT-45: approved camera controls as hostcalls.
#include "poko/mute/stdlib_camera.hpp"

#include <algorithm>

namespace poko::mute {
namespace {

constexpr std::uint32_t kSlotMask = 0xFFFFu;

CameraSlot* find_slot(CameraHostContext& ctx, std::uint32_t handle) noexcept {
  std::uint32_t slot = 0;
  std::uint32_t generation = 0;
  if (!decode_camera_handle(handle, &slot, &generation)) return nullptr;
  if (slot >= ctx.cameras.size()) return nullptr;
  CameraSlot& camera = ctx.cameras[slot];
  if (!camera.alive || camera.generation != generation) return nullptr;
  return &camera;
}

math::Fixed clamp_raw(math::Fixed value, std::int32_t low, std::int32_t high) noexcept {
  return math::Fixed::from_raw(std::clamp(value.raw(), low, high));
}

}  // namespace

std::uint32_t make_camera_handle(std::uint32_t slot, std::uint32_t generation) noexcept {
  if (slot >= kCameraMaxCameras || generation == 0 || generation > kCameraMaxGeneration)
    return kCameraInvalidHandle;
  return (generation << 16) | (slot + 1);
}

bool decode_camera_handle(std::uint32_t handle, std::uint32_t* slot,
                          std::uint32_t* generation) noexcept {
  if (handle == kCameraInvalidHandle) return false;
  const std::uint32_t low = handle & kSlotMask;
  const std::uint32_t gen = handle >> 16;
  if (low == 0 || gen == 0) return false;
  if (slot) *slot = low - 1;
  if (generation) *generation = gen;
  return true;
}

CameraView camera_clamp_view(CameraView view) noexcept {
  view.pitch = clamp_raw(view.pitch, kCameraMinPitchRaw, kCameraMaxPitchRaw);
  view.distance = clamp_raw(view.distance, kCameraMinDistanceRaw, kCameraMaxDistanceRaw);
  return view;
}

std::uint32_t camera_open(CameraHostContext& ctx, CameraView initial) {
  if (camera_count(ctx) >= kCameraMaxCameras) return kCameraInvalidHandle;
  for (std::size_t i = 0; i < ctx.cameras.size(); ++i) {
    CameraSlot& camera = ctx.cameras[i];
    // A generation that ran out stays retired: its handles can never be
    // reissued, so reuse would make two live handles indistinguishable.
    if (camera.alive || camera.generation > kCameraMaxGeneration) continue;
    camera.alive = true;
    camera.view = camera_clamp_view(initial);
    return make_camera_handle(static_cast<std::uint32_t>(i), camera.generation);
  }
  CameraSlot camera;
  camera.alive = true;
  camera.view = camera_clamp_view(initial);
  ctx.cameras.push_back(camera);
  return make_camera_handle(static_cast<std::uint32_t>(ctx.cameras.size() - 1),
                            camera.generation);
}

bool camera_close(CameraHostContext& ctx, std::uint32_t handle) {
  CameraSlot* camera = find_slot(ctx, handle);
  if (camera == nullptr) return false;
  camera->alive = false;
  // A slot whose generation reaches the ceiling retires for good: wrapping would
  // reissue handles that scripts cleared at an earlier tick may still hold, and
  // reuse would make two live handles indistinguishable.
  if (camera->generation < kCameraMaxGeneration)
    ++camera->generation;
  else
    camera->generation = kCameraMaxGeneration + 1;
  return true;
}

bool camera_write_view(CameraHostContext& ctx, std::uint32_t handle, CameraView view) {
  CameraSlot* camera = find_slot(ctx, handle);
  if (camera == nullptr) return false;
  camera->view = camera_clamp_view(view);
  return true;
}

const CameraSlot* camera_find(const CameraHostContext& ctx, std::uint32_t handle) noexcept {
  std::uint32_t slot = 0;
  std::uint32_t generation = 0;
  if (!decode_camera_handle(handle, &slot, &generation)) return nullptr;
  if (slot >= ctx.cameras.size()) return nullptr;
  const CameraSlot& camera = ctx.cameras[slot];
  if (!camera.alive || camera.generation != generation) return nullptr;
  return &camera;
}

std::uint32_t camera_count(const CameraHostContext& ctx) noexcept {
  std::uint32_t count = 0;
  for (const CameraSlot& camera : ctx.cameras)
    if (camera.alive) ++count;
  return count;
}

std::vector<std::uint32_t> camera_query(const CameraHostContext& ctx) {
  std::vector<std::uint32_t> handles;
  handles.reserve(ctx.cameras.size());
  for (std::size_t i = 0; i < ctx.cameras.size(); ++i) {
    const CameraSlot& camera = ctx.cameras[i];
    if (!camera.alive) continue;
    handles.push_back(make_camera_handle(static_cast<std::uint32_t>(i), camera.generation));
  }
  return handles;
}

std::size_t camera_flush(CameraHostContext& ctx) {
  std::size_t applied = 0;
  for (const CameraCommand& command : ctx.pending) {
    CameraSlot* camera = find_slot(ctx, command.handle);
    if (camera == nullptr) continue;
    switch (command.kind) {
      case CameraCommand::Kind::set_view:
        camera->view = camera_clamp_view(command.view);
        break;
      case CameraCommand::Kind::orbit: {
        CameraView view = camera->view;
        view.yaw = math::Fixed::from_raw(view.yaw.raw() + command.delta_yaw.raw());
        view.pitch = math::Fixed::from_raw(view.pitch.raw() + command.delta_pitch.raw());
        camera->view = camera_clamp_view(view);
        break;
      }
      case CameraCommand::Kind::zoom: {
        CameraView view = camera->view;
        view.distance =
            math::Fixed::from_raw(view.distance.raw() + command.delta_distance.raw());
        camera->view = camera_clamp_view(view);
        break;
      }
    }
    ++applied;
  }
  ctx.pending.clear();
  return applied;
}

std::vector<HostcallDef> camera_hostcall_defs(CameraHostContext& ctx) {
  std::vector<HostcallDef> defs;
  defs.reserve(6);
  const auto fail = []() -> HostcallResult {
    return HostcallResult{HostcallError{HostcallErrorCode::failed}};
  };
  // Captured by value: the defs outlive this function, so a reference to a local
  // lambda would dangle at the first guest call.
  const auto queue_full = [](const CameraHostContext& c) {
    return c.pending.size() >= kCameraMaxPendingCommands;
  };
  const auto raw_vector = [](HostcallArgs a, std::size_t first) {
    return math::FixedVec3{math::Fixed::from_raw(a[first]),
                           math::Fixed::from_raw(a[first + 1]),
                           math::Fixed::from_raw(a[first + 2])};
  };

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_count),
      .version = 1,
      .params = {},
      .result = HostType::integer,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (!a.empty()) return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        return HostcallResult{static_cast<std::int32_t>(camera_count(ctx))};
      }});

  // The rank is within the ascending, stable slot order, so repeated calls with
  // the same argument cannot skip or repeat a camera.
  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_at),
      .version = 1,
      .params = {HostType::integer},
      .result = HostType::integer,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (a.size() != 1 || a[0] < 0)
          return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const std::vector<std::uint32_t> hits = camera_query(ctx);
        const std::size_t rank = static_cast<std::size_t>(a[0]);
        return HostcallResult{rank < hits.size() ? static_cast<std::int32_t>(hits[rank])
                                                 : static_cast<std::int32_t>(kCameraInvalidHandle)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_view),
      .version = 1,
      .params = {HostType::integer, HostType::integer},
      .result = HostType::integer,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (a.size() != 2 || a[1] < 0 || a[1] > 5)
          return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const CameraSlot* camera = camera_find(ctx, static_cast<std::uint32_t>(a[0]));
        if (camera == nullptr) return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const CameraView& view = camera->view;
        const math::Fixed value =
            a[1] == 0 ? view.yaw
                      : a[1] == 1 ? view.pitch
                                  : a[1] == 2 ? view.distance
                                              : view.target[static_cast<std::size_t>(a[1] - 3)];
        return HostcallResult{value.raw()};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_set_view),
      .version = 1,
      .params = {HostType::integer, HostType::integer, HostType::integer, HostType::integer,
                 HostType::integer, HostType::integer, HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx, fail, queue_full, raw_vector](HostcallArgs a) -> HostcallResult {
        if (a.size() != 7) return fail();
        if (camera_find(ctx, static_cast<std::uint32_t>(a[0])) == nullptr) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(CameraCommand{
            .kind = CameraCommand::Kind::set_view,
            .handle = static_cast<std::uint32_t>(a[0]),
            .view = CameraView{math::Fixed::from_raw(a[1]), math::Fixed::from_raw(a[2]),
                               math::Fixed::from_raw(a[3]), raw_vector(a, 4)}});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_orbit),
      .version = 1,
      .params = {HostType::integer, HostType::integer, HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx, fail, queue_full](HostcallArgs a) -> HostcallResult {
        if (a.size() != 3) return fail();
        if (camera_find(ctx, static_cast<std::uint32_t>(a[0])) == nullptr) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(CameraCommand{
            .kind = CameraCommand::Kind::orbit,
            .handle = static_cast<std::uint32_t>(a[0]),
            .delta_yaw = math::Fixed::from_raw(a[1]),
            .delta_pitch = math::Fixed::from_raw(a[2])});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(CameraHostcall::camera_zoom),
      .version = 1,
      .params = {HostType::integer, HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_ui,
      .serializable = false,
      .handler = [&ctx, fail, queue_full](HostcallArgs a) -> HostcallResult {
        if (a.size() != 2) return fail();
        if (camera_find(ctx, static_cast<std::uint32_t>(a[0])) == nullptr) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(CameraCommand{
            .kind = CameraCommand::Kind::zoom,
            .handle = static_cast<std::uint32_t>(a[0]),
            .delta_distance = math::Fixed::from_raw(a[1])});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  return defs;
}

}  // namespace poko::mute
