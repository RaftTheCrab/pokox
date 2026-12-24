#include "poko/rhi/device/resource_retirement.hpp"

namespace poko::rhi {

ResourceRetirement::ResourceRetirement(std::uint32_t frames_in_flight) noexcept
    : frames_in_flight_(frames_in_flight) {
  pending_.reserve(kInitialCapacity);
}

void ResourceRetirement::complete_frame() noexcept { ++completed_; }

void ResourceRetirement::retire(void* owner, void (*destroy)(void*)) noexcept {
  if (owner == nullptr || destroy == nullptr) return;
  pending_.push_back(Entry{RetiredResource{owner, destroy}, completed_});
}

void ResourceRetirement::collect() noexcept {
  const auto completed = static_cast<std::uint64_t>(completed_);
  std::size_t safe = 0;
  while (safe < pending_.size()) {
    const auto retire_frame = static_cast<std::uint64_t>(pending_[safe].retire_frame);
    if (retire_frame + frames_in_flight_ > completed) break;
    destroy_entry(pending_[safe]);
    ++safe;
  }
  if (safe != 0) pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(safe));
}

void ResourceRetirement::flush() noexcept {
  for (auto& entry : pending_) destroy_entry(entry);
  pending_.clear();
}

void ResourceRetirement::destroy_entry(Entry& entry) noexcept {
  try {
    entry.resource.destroy(entry.resource.owner);
    ++destroyed_;
  } catch (...) {
    ++failures_;
  }
}

}  // namespace poko::rhi
