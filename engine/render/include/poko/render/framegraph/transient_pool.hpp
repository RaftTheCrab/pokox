#pragma once
// Transient render target pool (ENG-41). Passes ask for the same small set
// of intermediate targets every frame; creating one per use and freeing it
// on the release path churns the allocator and can stall the frame. The pool
// hands back a live target whose size and format match exactly, so a target
// an alternating pair of passes bounces between keeps being reused.
//
// A target is released only after a full idle window without a request
// (60 completed frames by default): long enough to cover a multi-frame
// render graph, short enough that a resize burst cannot strand a large
// target for good. Releasing goes through the caller's destroy hook, so the
// owner can route it through the frame retirement list instead of freeing
// it while the GPU may still read it.
//
// The pool owns no GPU object itself: creation and destruction are hooks,
// which is what makes the reuse and release rules testable without a
// device. Matching is on exact width, height and format; a request with a
// different description gets a second target rather than resizing a live
// one.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace poko::render {

struct RenderTargetDesc {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t format = 0;

  friend bool operator==(const RenderTargetDesc&, const RenderTargetDesc&) = default;
};

// The handle is the caller's opaque pointer; the pool never dereferences it.
class TransientRenderTargetPool final {
 public:
  // create() returns nullptr on failure and may throw; a throw propagates to
  // the caller and nothing is recorded. destroy() runs on the release path:
  // one that throws is counted by failures() and the remaining releases
  // still run. Without a matching hook the pool only tracks descriptions.
  struct Hooks {
    void* user = nullptr;
    void* (*create)(const RenderTargetDesc& desc, void* user) = nullptr;
    void (*destroy)(void* target, void* user) = nullptr;
  };

  // A target not requested for this many completed frames is released.
  static constexpr std::uint32_t kIdleFramesBeforeRelease = 60;

  explicit TransientRenderTargetPool(
      Hooks hooks,
      std::uint32_t idle_frames_before_release = kIdleFramesBeforeRelease);

  // Releases every live target, oldest first; this is the shutdown path and
  // a throwing destroy hook is counted rather than propagated.
  ~TransientRenderTargetPool();

  TransientRenderTargetPool(const TransientRenderTargetPool&) = delete;
  TransientRenderTargetPool& operator=(const TransientRenderTargetPool&) = delete;
  TransientRenderTargetPool(TransientRenderTargetPool&&) = delete;
  TransientRenderTargetPool& operator=(TransientRenderTargetPool&&) = delete;

  // Reuse a live target with an exactly matching description, or create one,
  // and mark it used for the current frame. Returns nullptr when there is no
  // create hook or it fails; a failed create is counted by failures() and
  // retried on the next request.
  [[nodiscard]] void* acquire(const RenderTargetDesc& desc);

  // One more frame has finished. Targets whose last request is at least the
  // idle window behind are released, in creation order.
  void advance_frame() noexcept;

  // Release everything still live now, oldest first, without waiting for the
  // idle window.
  void release_all() noexcept;

  std::uint32_t frames_completed() const noexcept { return frames_completed_; }
  std::uint32_t idle_frames_before_release() const noexcept { return idle_frames_; }
  // Live targets, requests that created or reused one, and targets dropped.
  std::size_t live() const noexcept { return entries_.size(); }
  std::size_t created() const noexcept { return created_; }
  std::size_t reused() const noexcept { return reused_; }
  std::size_t released() const noexcept { return released_; }
  // Create hooks that returned null and destroy hooks that threw.
  std::size_t failures() const noexcept { return failures_; }

 private:
  struct Entry {
    RenderTargetDesc desc;
    void* target = nullptr;
    std::uint32_t last_used_frame = 0;
  };

  void destroy_entry(void* target) noexcept;

  Hooks hooks_;
  std::uint32_t idle_frames_;
  std::uint32_t frames_completed_ = 0;
  std::size_t created_ = 0;
  std::size_t reused_ = 0;
  std::size_t released_ = 0;
  std::size_t failures_ = 0;
  std::vector<Entry> entries_;
};

}  // namespace poko::render
