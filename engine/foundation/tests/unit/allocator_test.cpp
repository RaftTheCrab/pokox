// ENG-32: allocator hierarchy — per-arena watermarks, leak report, alignment,
// exhaustion and handle lifetime.
#include "poko/foundation/allocator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using poko::memory::Allocator;
using poko::memory::ArenaId;
using poko::memory::Block;

template <std::size_t Bytes>
struct Storage {
  alignas(64) std::array<std::byte, Bytes> bytes{};
  std::span<std::byte> span() { return {bytes.data(), bytes.size()}; }
};

bool is_aligned(const std::byte* pointer, std::size_t alignment) {
  return pointer != nullptr &&
         reinterpret_cast<std::uintptr_t>(pointer) % alignment == 0;
}

void test_watermark_tracks_peak() {
  Allocator allocator;
  Storage<1024> storage;
  const ArenaId arena = allocator.create_arena("level", storage.span(), 16);
  CHECK(arena);

  const Block first = allocator.allocate(arena, 256, 16, "chunk");
  CHECK(first);
  CHECK(allocator.used(arena) == 256);
  CHECK(allocator.peak(arena) == 256);

  CHECK(allocator.deallocate(first));
  CHECK(allocator.used(arena) == 0);
  CHECK(allocator.peak(arena) == 256);

  const Block second = allocator.allocate(arena, 64, 16, "chunk");
  CHECK(second);
  CHECK(allocator.used(arena) == 64);
  CHECK(allocator.peak(arena) == 256);
  CHECK(allocator.deallocate(second));
}

void test_watermarks_are_per_arena() {
  Allocator allocator;
  Storage<512> small;
  Storage<2048> large;
  const ArenaId small_arena = allocator.create_arena("frame", small.span(), 8);
  const ArenaId large_arena = allocator.create_arena("level", large.span(), 8);

  const Block a = allocator.allocate(small_arena, 128, 8, "a");
  const Block b = allocator.allocate(large_arena, 1024, 8, "b");
  CHECK(a && b);
  CHECK(allocator.peak(small_arena) == 128);
  CHECK(allocator.peak(large_arena) == 1024);
  CHECK(allocator.used(small_arena) == 128);
  CHECK(allocator.used(large_arena) == 1024);

  CHECK(allocator.deallocate(b));
  CHECK(allocator.used(large_arena) == 0);
  CHECK(allocator.peak(large_arena) == 1024);
  CHECK(allocator.peak(small_arena) == 128);
  CHECK(allocator.deallocate(a));
}

void test_leak_report_names_arena_and_tag() {
  Allocator allocator;
  Storage<512> level;
  Storage<256> frame_storage;
  const ArenaId level_arena = allocator.create_arena("level", level.span(), 16);
  const ArenaId frame_arena = allocator.create_arena("frame", frame_storage.span(), 16);

  const Block kept = allocator.allocate(level_arena, 96, 16, "mesh");
  const Block scratch = allocator.allocate(frame_arena, 32, 16, "scratch");
  const Block released = allocator.allocate(level_arena, 48, 16, "temp");
  CHECK(kept && scratch && released);
  CHECK(allocator.deallocate(released));

  const auto leaks = allocator.leak_report();
  CHECK(leaks.size() == 2);
  CHECK(leaks.at(0).arena == "level");
  CHECK(leaks.at(0).tag == "mesh");
  CHECK(leaks.at(0).bytes == 96);
  CHECK(leaks.at(1).arena == "frame");
  CHECK(leaks.at(1).tag == "scratch");
  CHECK(leaks.at(1).bytes == 32);
  CHECK(allocator.outstanding_blocks() == 2);
  CHECK(allocator.outstanding_bytes() == 128);

  CHECK(allocator.deallocate(kept));
  CHECK(allocator.deallocate(scratch));
  CHECK(allocator.leak_report().empty());
  CHECK(allocator.outstanding_blocks() == 0);
  CHECK(allocator.outstanding_bytes() == 0);
}

void test_alignment_holds_for_every_block() {
  Allocator allocator;
  Storage<4096> storage;
  const ArenaId arena = allocator.create_arena("aligned", storage.span(), 8);

  std::vector<Block> blocks;
  for (std::size_t alignment : {std::size_t{1}, std::size_t{8}, std::size_t{16},
                                std::size_t{64}, std::size_t{128}}) {
    for (int i = 0; i < 4; ++i) {
      const Block block = allocator.allocate(arena, 24 + alignment, alignment, "aligned");
      CHECK(block);
      CHECK(is_aligned(allocator.data(block), alignment));
      blocks.push_back(block);
    }
  }
  for (const Block block : blocks) CHECK(allocator.deallocate(block));
  CHECK(allocator.used(arena) == 0);
}

void test_exhaustion_is_a_rejected_handle() {
  Allocator allocator;
  Storage<256> storage;
  const ArenaId arena = allocator.create_arena("tiny", storage.span(), 16);

  const Block fits = allocator.allocate(arena, 256, 16, "all");
  CHECK(fits);
  const Block too_big = allocator.allocate(arena, 1, 16, "none");
  CHECK(!too_big);
  CHECK(allocator.used(arena) == 256);
  CHECK(allocator.deallocate(fits));
  CHECK(allocator.leak_report().empty());

  const Block again = allocator.allocate(arena, 256, 16, "all");
  CHECK(again);
  CHECK(allocator.deallocate(again));
}

void test_stale_and_double_free_are_rejected() {
  Allocator allocator;
  Storage<512> storage;
  const ArenaId arena = allocator.create_arena("lifetime", storage.span(), 16);
  const Block block = allocator.allocate(arena, 64, 16, "block");
  CHECK(block);
  CHECK(allocator.deallocate(block));
  CHECK(!allocator.deallocate(block));  // double free
  CHECK(allocator.data(block) == nullptr);

  const Block reused = allocator.allocate(arena, 64, 16, "block");
  CHECK(reused);
  CHECK(!(reused == block));  // generation moved on
  CHECK(allocator.deallocate(reused));

  CHECK(!allocator.deallocate(Block{}));
  CHECK(!allocator.deallocate(Block{999, 0}));
  CHECK(!allocator.allocate(ArenaId{}, 16, 16));
  CHECK(!allocator.allocate(arena, 0, 16));
  CHECK(!allocator.allocate(arena, 16, 3));  // not a power of two
  CHECK(allocator.used(arena) == 0);
}

void test_freed_regions_coalesce() {
  Allocator allocator;
  Storage<1024> storage;
  const ArenaId arena = allocator.create_arena("coalesce", storage.span(), 16);

  const Block a = allocator.allocate(arena, 256, 16, "a");
  const Block b = allocator.allocate(arena, 256, 16, "b");
  const Block c = allocator.allocate(arena, 256, 16, "c");
  CHECK(a && b && c);
  CHECK(allocator.deallocate(a));
  CHECK(allocator.deallocate(b));
  const Block joined = allocator.allocate(arena, 512, 16, "joined");
  CHECK(joined);  // only fits if a and b merged
  CHECK(allocator.used(arena) == 768);
  CHECK(allocator.deallocate(joined));
  CHECK(allocator.deallocate(c));
  CHECK(allocator.leak_report().empty());
}

}  // namespace

int main() {
  test_watermark_tracks_peak();
  test_watermarks_are_per_arena();
  test_leak_report_names_arena_and_tag();
  test_alignment_holds_for_every_block();
  test_exhaustion_is_a_rejected_handle();
  test_stale_and_double_free_are_rejected();
  test_freed_regions_coalesce();

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("allocator: all checks passed");
  return 0;
}
