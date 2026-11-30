#include "poko/render/framegraph/transient_pool.hpp"

namespace poko::render {

TransientRenderTargetPool::TransientRenderTargetPool(
    Hooks hooks, std::uint32_t idle_frames_before_release)
    : hooks_(hooks), idle_frames_(idle_frames_before_release) {
  // Reserving the common case keeps an acquire from reallocating the entry
  // list under a caller that holds a previously returned handle.
  entries_.reserve(16);
}

TransientRenderTargetPool::~TransientRenderTargetPool() { release_all(); }

void* TransientRenderTargetPool::acquire(const RenderTargetDesc& desc) {
  for (Entry& entry : entries_) {
    if (entry.desc == desc) {
      entry.last_used_frame = frames_completed_;
      ++reused_;
      return entry.target;
    }
  }
  if (hooks_.create == nullptr) {
    ++failures_;
    return nullptr;
  }
  void* target = hooks_.create(desc, hooks_.user);
  if (target == nullptr) {
    ++failures_;
    return nullptr;
  }
  entries_.push_back(Entry{desc, target, frames_completed_});
  ++created_;
  return target;
}

void TransientRenderTargetPool::advance_frame() noexcept {
  ++frames_completed_;
  std::size_t keep = 0;
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    Entry& entry = entries_[i];
    if (frames_completed_ - entry.last_used_frame >= idle_frames_) {
      destroy_entry(entry.target);
      continue;
    }
    if (keep != i) entries_[keep] = entry;
    ++keep;
  }
  entries_.resize(keep);
}

void TransientRenderTargetPool::release_all() noexcept {
  for (Entry& entry : entries_) destroy_entry(entry.target);
  entries_.clear();
}

void TransientRenderTargetPool::destroy_entry(void* target) noexcept {
  ++released_;
  if (hooks_.destroy == nullptr) return;
  try {
    hooks_.destroy(target, hooks_.user);
  } catch (...) {
    ++failures_;
  }
}

}  // namespace poko::render
