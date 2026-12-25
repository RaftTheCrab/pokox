#include "poko/render/remote_pose_interpolator.hpp"

#include <algorithm>
#include <cmath>

namespace poko::render {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;

float lerp(float a, float b, float t) noexcept { return a + (b - a) * t; }

// Shortest-arc yaw interpolation: wraps the delta into (-pi, pi].
float lerp_yaw(float a, float b, float t) noexcept {
  double delta = std::fmod(static_cast<double>(b) - static_cast<double>(a) + kTwoPi * 0.5, kTwoPi);
  if (delta < 0.0) delta += kTwoPi;
  delta -= kTwoPi * 0.5;
  return static_cast<float>(static_cast<double>(a) + delta * static_cast<double>(t));
}

}  // namespace

RemotePoseInterpolator::RemotePoseInterpolator(double tick_hz, double delay_ticks) noexcept {
  if (tick_hz > 0.0 && std::isfinite(tick_hz)) tick_hz_ = tick_hz;
  if (delay_ticks >= 0.0 && std::isfinite(delay_ticks)) delay_ticks_ = delay_ticks;
}

void RemotePoseInterpolator::clear() noexcept {
  snapshots_.clear();
  presentation_tick_ = 0.0;
}

bool RemotePoseInterpolator::push(std::uint64_t tick, std::span<const RemotePose> poses) {
  if (!snapshots_.empty() && tick <= snapshots_.back().tick) return false;
  const bool first = snapshots_.empty();
  Snapshot snapshot;
  snapshot.tick = tick;
  snapshot.poses.assign(poses.begin(), poses.end());
  snapshots_.push_back(std::move(snapshot));
  while (snapshots_.size() > kBufferSize) snapshots_.pop_front();
  if (first) {
    presentation_tick_ = std::max(0.0, static_cast<double>(tick) - delay_ticks_);
  }
  return true;
}

void RemotePoseInterpolator::advance(double dt_seconds) noexcept {
  if (snapshots_.empty() || !(dt_seconds > 0.0) || !std::isfinite(dt_seconds)) return;
  presentation_tick_ += dt_seconds * tick_hz_;
  const double max_tick = static_cast<double>(snapshots_.back().tick) + kMaxExtrapolationTicks;
  if (presentation_tick_ > max_tick) presentation_tick_ = max_tick;
  // Once the history window is full, an older front was dropped: never sample
  // before the oldest buffered snapshot.
  if (snapshots_.size() == kBufferSize) {
    const double min_tick = static_cast<double>(snapshots_.front().tick);
    if (presentation_tick_ < min_tick) presentation_tick_ = min_tick;
  }
}

const RemotePose* RemotePoseInterpolator::pose_at(const Snapshot& snapshot,
                                                  std::size_t slot) noexcept {
  return slot < snapshot.poses.size() ? &snapshot.poses[slot] : nullptr;
}

std::size_t RemotePoseInterpolator::slot_count() const noexcept {
  return snapshots_.empty() ? 0 : snapshots_.back().poses.size();
}

std::size_t RemotePoseInterpolator::buffered_snapshots() const noexcept {
  return snapshots_.size();
}

double RemotePoseInterpolator::presentation_tick() const noexcept { return presentation_tick_; }

RemotePose RemotePoseInterpolator::sample(std::size_t slot) const noexcept {
  if (snapshots_.empty()) return {};
  const Snapshot& newest = snapshots_.back();
  const RemotePose* newest_pose = pose_at(newest, slot);
  if (newest_pose == nullptr) return {};

  const Snapshot& oldest = snapshots_.front();
  if (snapshots_.size() == 1 || presentation_tick_ <= static_cast<double>(oldest.tick)) {
    // Before history: hold the oldest pose (covers the startup delay window).
    const RemotePose* pose = pose_at(oldest, slot);
    return pose ? *pose : *newest_pose;
  }

  if (presentation_tick_ >= static_cast<double>(newest.tick)) {
    // Underrun: extrapolate one tick from the last two snapshots' velocity.
    if (snapshots_.size() < 2) return *newest_pose;
    const Snapshot& previous = snapshots_[snapshots_.size() - 2];
    const RemotePose* a = pose_at(previous, slot);
    const double span = static_cast<double>(newest.tick - previous.tick);
    if (a == nullptr || span <= 0.0) return *newest_pose;
    const double dt = std::min(presentation_tick_ - static_cast<double>(newest.tick),
                               kMaxExtrapolationTicks);
    const float t = static_cast<float>(1.0 + dt / span);
    return RemotePose{lerp(a->x, newest_pose->x, t), lerp(a->z, newest_pose->z, t),
                      lerp_yaw(a->yaw, newest_pose->yaw, t)};
  }

  for (std::size_t i = 1; i < snapshots_.size(); ++i) {
    const Snapshot& b = snapshots_[i];
    if (static_cast<double>(b.tick) < presentation_tick_) continue;
    const Snapshot& a = snapshots_[i - 1];
    const RemotePose* pa = pose_at(a, slot);
    const RemotePose* pb = pose_at(b, slot);
    if (pa == nullptr) return pb ? *pb : *newest_pose;
    if (pb == nullptr) return *pa;
    const double span = static_cast<double>(b.tick - a.tick);
    const float t =
        span > 0.0
            ? static_cast<float>((presentation_tick_ - static_cast<double>(a.tick)) / span)
            : 1.0f;
    return RemotePose{lerp(pa->x, pb->x, t), lerp(pa->z, pb->z, t),
                      lerp_yaw(pa->yaw, pb->yaw, t)};
  }
  return *newest_pose;
}

}  // namespace poko::render
