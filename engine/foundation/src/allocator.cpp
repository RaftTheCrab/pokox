#include "poko/foundation/allocator.hpp"

#include <algorithm>
#include <cstdint>

namespace poko::memory {
namespace {

bool is_power_of_two(std::size_t value) {
  return value != 0 && (value & (value - 1)) == 0;
}

std::uintptr_t align_up_address(std::uintptr_t value, std::size_t alignment) {
  return (value + alignment - 1) & ~static_cast<std::uintptr_t>(alignment - 1);
}

}  // namespace

ArenaId Allocator::create_arena(std::string_view name,
                                           std::span<std::byte> storage,
                                           std::size_t alignment) {
  if (!is_power_of_two(alignment)) return {};
  Arena arena;
  arena.name.assign(name);
  arena.base = storage.data();
  arena.capacity = storage.size();
  arena.alignment = alignment;
  if (arena.capacity != 0) arena.free.push_back(Region{0, arena.capacity});
  arenas_.push_back(std::move(arena));
  return ArenaId{static_cast<std::uint32_t>(arenas_.size())};
}

Block Allocator::allocate(ArenaId arena_id, std::size_t bytes,
                                     std::size_t alignment, std::string_view tag) {
  Arena* arena = get(arena_id);
  if (arena == nullptr || bytes == 0 || !is_power_of_two(alignment)) return {};
  const std::size_t align = std::max(alignment, arena->alignment);

  // Best fit keeps large tail regions intact for the big allocations that
  // follow; ties go to the lowest offset so the layout stays deterministic.
  std::size_t chosen = arena->free.size();
  std::size_t chosen_offset = 0;
  std::size_t chosen_size = 0;
  std::size_t chosen_waste = 0;
  const auto base_address = reinterpret_cast<std::uintptr_t>(arena->base);
  for (std::size_t i = 0; i < arena->free.size(); ++i) {
    const Region& region = arena->free[i];
    const auto start = align_up_address(base_address + region.offset, align) - base_address;
    if (start < region.offset) continue;
    const std::size_t padding = start - region.offset;
    if (region.size < padding || region.size - padding < bytes) continue;
    const std::size_t waste = region.size - padding - bytes;
    if (chosen == arena->free.size() || waste < chosen_waste) {
      chosen = i;
      chosen_offset = start;
      chosen_size = region.size;
      chosen_waste = waste;
    }
  }
  if (chosen == arena->free.size()) return {};

  const std::size_t padding = chosen_offset - arena->free[chosen].offset;
  const std::size_t tail = chosen_size - padding - bytes;
  if (tail == 0) {
    arena->free.erase(arena->free.begin() + static_cast<std::ptrdiff_t>(chosen));
  } else {
    arena->free[chosen] = Region{chosen_offset + bytes, tail};
  }
  if (padding != 0) {
    arena->free.push_back(Region{chosen_offset - padding, padding});
  }

  std::uint32_t slot = 0;
  if (!free_records_.empty()) {
    slot = free_records_.back();
    free_records_.pop_back();
  } else {
    records_.push_back(Record{});
    slot = static_cast<std::uint32_t>(records_.size()) - 1;
  }
  Record& record = records_[slot];
  record.arena = arena_id;
  record.offset = chosen_offset;
  record.size = bytes;
  record.tag.assign(tag);
  record.live = true;

  arena->used += bytes;
  arena->peak = std::max(arena->peak, arena->used);
  return Block{slot + 1, record.generation};
}

bool Allocator::deallocate(Block block) {
  if (!block) return false;
  const std::size_t slot = static_cast<std::size_t>(block.index) - 1;
  if (slot >= records_.size()) return false;
  Record& record = records_[slot];
  if (!record.live || record.generation != block.generation) return false;
  Arena* arena = get(record.arena);
  if (arena == nullptr) return false;

  record.live = false;
  record.tag.clear();
  ++record.generation;

  arena->used -= record.size;
  arena->free.push_back(Region{record.offset, record.size});
  std::sort(arena->free.begin(), arena->free.end(),
            [](const Region& a, const Region& b) { return a.offset < b.offset; });
  for (std::size_t i = 1; i < arena->free.size();) {
    Region& previous = arena->free[i - 1];
    const Region& current = arena->free[i];
    if (previous.offset + previous.size == current.offset) {
      previous.size += current.size;
      arena->free.erase(arena->free.begin() + static_cast<std::ptrdiff_t>(i));
    } else {
      ++i;
    }
  }
  free_records_.push_back(static_cast<std::uint32_t>(slot));
  return true;
}

std::size_t Allocator::used(ArenaId arena) const {  const Arena* found = get(arena);
  return found == nullptr ? 0 : found->used;
}

std::size_t Allocator::peak(ArenaId arena) const {
  const Arena* found = get(arena);
  return found == nullptr ? 0 : found->peak;
}

std::vector<Allocator::Leak> Allocator::leak_report() const {
  std::vector<Leak> leaks;
  for (const Record& record : records_) {
    if (!record.live) continue;
    const Arena* arena = get(record.arena);
    leaks.push_back(Leak{arena == nullptr ? std::string{} : arena->name, record.tag,
                         record.size});
  }
  return leaks;
}

std::byte* Allocator::data(Block block) const {
  if (!block) return nullptr;
  const std::size_t slot = static_cast<std::size_t>(block.index) - 1;
  if (slot >= records_.size()) return nullptr;
  const Record& record = records_[slot];
  if (!record.live || record.generation != block.generation) return nullptr;
  const Arena* arena = get(record.arena);
  return arena == nullptr ? nullptr : arena->base + record.offset;
}

std::size_t Allocator::outstanding_blocks() const {
  std::size_t count = 0;
  for (const Record& record : records_) {
    if (record.live) ++count;
  }
  return count;
}

std::size_t Allocator::outstanding_bytes() const {
  std::size_t total = 0;
  for (const Record& record : records_) {
    if (record.live) total += record.size;
  }
  return total;
}

Allocator::Arena* Allocator::get(ArenaId arena) {
  if (!arena || arena.index > arenas_.size()) return nullptr;
  return &arenas_[arena.index - 1];
}

const Allocator::Arena* Allocator::get(ArenaId arena) const {
  if (!arena || arena.index > arenas_.size()) return nullptr;
  return &arenas_[arena.index - 1];
}

}  // namespace poko::memory
