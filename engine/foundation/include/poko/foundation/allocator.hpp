#pragma once

// ENG-32: allocator hierarchy with tracking. Arenas are carved from storage the
// caller owns; nothing here touches the heap for the arena backing itself. Each
// arena keeps a running usage and a peak (its watermark), and every live block
// is recorded with its arena and tag so a leak report can name what is still
// outstanding when a frame or a level shuts down.
//
// Blocks are handles, not pointers: a handle carries a slot index and a
// generation, so a stale or double-freed handle is rejected instead of
// silently corrupting the free list. Allocation never throws; exhaustion
// returns an empty handle and leaves the arena untouched.
//
// One allocator is owned by one thread. There is no internal locking; the
// hierarchy is meant to be the per-thread substrate, not a shared service.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::memory {

struct ArenaId {
  std::uint32_t index = 0;
  explicit operator bool() const { return index != 0; }
  friend bool operator==(ArenaId, ArenaId) = default;
};

struct Block {
  std::uint32_t index = 0;
  std::uint32_t generation = 0;
  explicit operator bool() const { return index != 0; }
  friend bool operator==(Block, Block) = default;
};

class Allocator {
 public:
  struct Leak {
    std::string arena;
    std::string tag;
    std::size_t bytes = 0;
  };

  Allocator() = default;
  Allocator(const Allocator&) = delete;
  Allocator& operator=(const Allocator&) = delete;

  // Registers an arena over `storage`. The span must outlive the allocator.
  // `alignment` is the minimum alignment every block in this arena gets.
  ArenaId create_arena(std::string_view name, std::span<std::byte> storage,
                       std::size_t alignment = alignof(std::max_align_t));

  // Carves `bytes` at `alignment` (rounded up to the arena's minimum). An
  // exhausted or invalid arena, or a non-power-of-two alignment, returns {}.
  Block allocate(ArenaId arena, std::size_t bytes, std::size_t alignment = 1,
                 std::string_view tag = {});

  // Returns the block to its arena. A stale, double-freed or foreign handle
  // returns false and changes nothing.
  bool deallocate(Block block);

  // Start of a live block, or nullptr for a stale handle.
  std::byte* data(Block block) const;

  std::size_t used(ArenaId arena) const;
  std::size_t peak(ArenaId arena) const;

  // Every block still outstanding, in allocation order, across all arenas.
  std::vector<Leak> leak_report() const;

  std::size_t outstanding_blocks() const;
  std::size_t outstanding_bytes() const;

 private:
  struct Region {
    std::size_t offset = 0;
    std::size_t size = 0;
  };

  struct Arena {
    std::string name;
    std::byte* base = nullptr;
    std::size_t capacity = 0;
    std::size_t alignment = 1;
    std::size_t used = 0;
    std::size_t peak = 0;
    std::vector<Region> free;
  };

  struct Record {
    ArenaId arena;
    std::size_t offset = 0;
    std::size_t size = 0;
    std::string tag;
    std::uint32_t generation = 0;
    bool live = false;
  };

  Arena* get(ArenaId arena);
  const Arena* get(ArenaId arena) const;

  std::vector<Arena> arenas_;
  std::vector<Record> records_;
  std::vector<std::uint32_t> free_records_;
};

}  // namespace poko::memory
