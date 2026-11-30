#pragma once
// Deferred destruction of GPU resources (ENG-40). A resource the CPU drops
// while the GPU may still read it has to outlive the frame that last used
// it; freeing it on the release path is the classic "deleted while in
// flight" corruption, and waiting on the device there stalls the frame.
//
// The retirement list records each drop against the completed-frame counter
// and frees it only once a full ring of frames has left the device, so:
//   - retire() never waits and never destroys; it only records the drop.
//   - collect() frees the FIFO prefix whose frame has left the ring, so
//     resources last used by older frames are released first.
//   - flush() frees everything and is the shutdown path, run once the device
//     is idle or torn down.
//   - A destroy hook that throws is counted and the remaining hooks still
//     run: one bad destructor must not strand the list.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace poko::rhi {

// A retired resource is its address plus a destroy hook, so recording a drop
// allocates no closure and runs no destructor on the release path. The hook
// is allowed to throw: the list counts the failure and carries on.
struct RetiredResource {
  void* owner = nullptr;
  void (*destroy)(void*) = nullptr;
};

class ResourceRetirement {
 public:
  // Matches the frames-in-flight ring every presented frame is recorded
  // against; a drop at frame N becomes collectable at frame N + this.
  static constexpr std::uint32_t kFramesInFlight = 3;

  explicit ResourceRetirement(std::uint32_t frames_in_flight = kFramesInFlight) noexcept;

  // One more frame's GPU work has finished; advances the safe point.
  void complete_frame() noexcept;

  // Record a drop. A null owner or a null hook means there is nothing to
  // free and the call is ignored. This is the release path: no waits, no
  // destruction.
  void retire(void* owner, void (*destroy)(void*)) noexcept;

  // Destroy the resources whose ring has passed. Safe to call every frame,
  // any number of times; it never destroys the same resource twice.
  void collect() noexcept;

  // Destroy everything still pending, oldest first, and empty the list.
  void flush() noexcept;

  std::uint32_t completed_frames() const noexcept { return completed_; }
  std::uint32_t frames_in_flight() const noexcept { return frames_in_flight_; }
  std::size_t pending() const noexcept { return pending_.size(); }
  std::size_t destroyed() const noexcept { return destroyed_; }
  std::size_t failures() const noexcept { return failures_; }

 private:
  struct Entry {
    RetiredResource resource;
    std::uint32_t retire_frame = 0;
  };

  static constexpr std::size_t kInitialCapacity = 64;

  void destroy_entry(Entry& entry) noexcept;

  std::uint32_t frames_in_flight_;
  std::uint32_t completed_ = 0;
  std::size_t destroyed_ = 0;
  std::size_t failures_ = 0;
  std::vector<Entry> pending_;
};

}  // namespace poko::rhi
