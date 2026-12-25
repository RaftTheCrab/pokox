#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

namespace poko::render {

// R6: one remote player's pose for presentation, in caller-chosen units.
struct RemotePose {
  float x = 0.0f;
  float z = 0.0f;
  float yaw = 0.0f;  // radians, interpolated along the shortest arc
};

// Buffers the newest SNAP poses (30 Hz on the wire) and samples them at a
// render-rate presentation tick, so remote players move smoothly at 60 fps.
// Purely presentational: the local player stays on its own fixed-point sim.
class RemotePoseInterpolator {
 public:
  static constexpr std::size_t kBufferSize = 3;
  static constexpr double kDefaultTickHz = 30.0;
  static constexpr double kDefaultDelayTicks = 1.0;
  static constexpr double kMaxExtrapolationTicks = 1.0;

  explicit RemotePoseInterpolator(double tick_hz = kDefaultTickHz,
                                  double delay_ticks = kDefaultDelayTicks) noexcept;

  void clear() noexcept;

  // Stores a snapshot when its tick is newer than the last stored one.
  // Returns false for stale or duplicate ticks. Ticks need not be consecutive.
  bool push(std::uint64_t tick, std::span<const RemotePose> poses);

  // Advances the presentation clock by dt seconds (negative dt ignored).
  void advance(double dt_seconds) noexcept;

  // Sampled pose for `slot` at the presentation tick; extrapolates at most one
  // tick past the newest snapshot. Unknown slots return a default pose.
  [[nodiscard]] RemotePose sample(std::size_t slot) const noexcept;
  [[nodiscard]] std::size_t slot_count() const noexcept;
  [[nodiscard]] std::size_t buffered_snapshots() const noexcept;
  [[nodiscard]] double presentation_tick() const noexcept;

 private:
  struct Snapshot {
    std::uint64_t tick = 0;
    std::vector<RemotePose> poses;
  };

  [[nodiscard]] static const RemotePose* pose_at(const Snapshot& snapshot,
                                                 std::size_t slot) noexcept;

  double tick_hz_ = kDefaultTickHz;
  double delay_ticks_ = kDefaultDelayTicks;
  double presentation_tick_ = 0.0;
  std::deque<Snapshot> snapshots_;
};

}  // namespace poko::render
