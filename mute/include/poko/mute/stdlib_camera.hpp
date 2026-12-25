#pragma once

#include "poko/mute/hostcall.hpp"

#include "poko/foundation/fixed.hpp"
#include "poko/foundation/fixed_vec.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace poko::mute {

// MUT-45: approved camera controls behind the MUT-35 hostcall boundary.
//
// A camera is host-owned presentation state. The host opens one slot per view it
// draws and closes it again; scripts may read a camera and re-aim it but never
// create or destroy one, so the set of cameras a client frames is the set its
// host opened, not something a rule can grow.
//
// Handles reuse the MUT-43 encoding, (generation << 16) | (slot + 1), and 0 is
// never issued. A released slot's generation advances, so a stale handle fails
// instead of silently addressing whatever reused the slot.
//
// Authority policy. Reading and re-aiming need only the Ui capability: a camera
// is presentation, and nothing here reaches simulation state. View changes never
// mutate the camera while the script runs; they are queued and applied by the
// host in submission order at the tick boundary, exactly like MUT-44 transforms,
// so a script observes one consistent camera per tick and a handle a host
// released earlier in the same tick is dropped. The defs are marked
// non-serializable: a replay whose result depended on camera framing would make
// the tick hash presentation-dependent, and camera state is deliberately outside
// it.
enum class CameraHostcall : std::uint32_t {
  camera_count = 137,       // () -> live camera count
  camera_at = 138,          // (rank) -> handle, or 0 when out of range
  camera_view = 139,        // (handle, field 0..5) -> raw Q16.16 yaw/pitch/distance/target x,y,z
  camera_set_view = 140,    // (handle, yaw, pitch, distance, tx, ty, tz) -> 1 queued, fails on stale handle
  camera_orbit = 141,       // (handle, delta_yaw, delta_pitch) -> 1 queued
  camera_zoom = 142,        // (handle, delta_distance) -> 1 queued
};

inline constexpr std::uint32_t kCameraInvalidHandle = 0;
inline constexpr std::uint32_t kCameraMaxCameras = 8;
inline constexpr std::uint32_t kCameraMaxPendingCommands = 64;
inline constexpr std::uint32_t kCameraMaxGeneration = 65535;

// Aim limits, raw Q16.16: pitch stays off the poles (+-1.4 rad, inside the
// +-pi/2 where the look-at basis degenerates) and distance stays between 0.5 m
// and 20 m, the same window `render::OrbitCamera` clamps to, so an approved aim
// is never silently re-clamped by the renderer. A script can frame a scene but
// cannot put the eye inside the target or retire it with a zoom of zero.
inline constexpr std::int32_t kCameraMinPitchRaw = -91750;
inline constexpr std::int32_t kCameraMaxPitchRaw = 91750;
inline constexpr std::int32_t kCameraMinDistanceRaw = 32768;
inline constexpr std::int32_t kCameraMaxDistanceRaw = 1310720;
inline constexpr std::int32_t kCameraDefaultDistanceRaw = 196608;

// One camera's aim: an orbit angle around the target, the distance along it, and
// the target itself. Yaw is unbounded and wraps at the host's renderer.
struct CameraView {
  math::Fixed yaw{};
  math::Fixed pitch{};
  math::Fixed distance = math::Fixed::from_raw(kCameraDefaultDistanceRaw);
  math::FixedVec3 target{};
};

struct CameraSlot {
  CameraView view{};
  std::uint32_t generation = 1;
  bool alive = false;
};

struct CameraCommand {
  enum class Kind : std::uint8_t { set_view, orbit, zoom };
  Kind kind = Kind::set_view;
  std::uint32_t handle = kCameraInvalidHandle;
  CameraView view{};
  math::Fixed delta_yaw{};
  math::Fixed delta_pitch{};
  math::Fixed delta_distance{};
};

// Host-owned camera set the handlers close over. Slots are plain values; guests
// only ever see integer handles.
struct CameraHostContext {
  std::vector<CameraSlot> cameras;
  std::vector<CameraCommand> pending;
};

[[nodiscard]] std::uint32_t make_camera_handle(std::uint32_t slot,
                                               std::uint32_t generation) noexcept;
[[nodiscard]] bool decode_camera_handle(std::uint32_t handle, std::uint32_t* slot,
                                        std::uint32_t* generation) noexcept;

// Clamps pitch and distance into the limits above and leaves yaw and target
// alone. Flush calls it, so a queued aim is always in range when it lands.
[[nodiscard]] CameraView camera_clamp_view(CameraView view) noexcept;

// Immediate host-side operations. `camera_open` is the only way a slot appears;
// it fails once kCameraMaxCameras live cameras exist. `camera_close` retires the
// slot and advances its generation.
[[nodiscard]] std::uint32_t camera_open(CameraHostContext& ctx, CameraView initial);
[[nodiscard]] bool camera_close(CameraHostContext& ctx, std::uint32_t handle);
[[nodiscard]] bool camera_write_view(CameraHostContext& ctx, std::uint32_t handle,
                                     CameraView view);
[[nodiscard]] const CameraSlot* camera_find(const CameraHostContext& ctx,
                                            std::uint32_t handle) noexcept;

// Live cameras in ascending slot order, as handles.
[[nodiscard]] std::uint32_t camera_count(const CameraHostContext& ctx) noexcept;
[[nodiscard]] std::vector<std::uint32_t> camera_query(const CameraHostContext& ctx);

// Applies the pending buffer in submission order and clears it. Returns how many
// commands took effect; a command whose handle went stale earlier in the same
// flush is dropped and not counted. Nothing outside the camera set is touched.
std::size_t camera_flush(CameraHostContext& ctx);

[[nodiscard]] std::vector<HostcallDef> camera_hostcall_defs(CameraHostContext& ctx);

}  // namespace poko::mute
