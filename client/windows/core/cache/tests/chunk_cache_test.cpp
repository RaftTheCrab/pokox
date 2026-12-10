#include "poko/client/chunk_cache.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::client;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "CLI-05 failed: " << message << '\n';
    std::exit(1);
  }
}

// A valid 64-hex CID derived from an index.
std::string cid(int i) {
  std::string s(64, '0');
  char buf[9];
  std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(i));
  for (int k = 0; k < 8; ++k) s[56 + k] = buf[k];
  return s;
}
}  // namespace

int main() {
  // The production cap is 8 GiB.
  static_assert(kChunkCacheCapBytes == (std::uint64_t{8} << 30), "cap must be 8 GiB");

  // Small cap for deterministic eviction: 1000 bytes, 200-byte chunk cap.
  ChunkCache cache(1000, 200);

  check(cache.put("not-a-cid", 100) == CacheError::invalid_cid, "bad cid accepted");
  check(cache.put(cid(0), 0) == CacheError::invalid_size, "zero size accepted");
  check(cache.put(cid(0), 300) == CacheError::chunk_too_large, "oversize chunk accepted");

  // Fill with eight 100-byte chunks: used = 800.
  for (int i = 0; i < 8; ++i) check(cache.put(cid(i), 100) == CacheError::none, "put failed");
  check(cache.used_bytes() == 800, "used bytes wrong after fill");
  check(cache.count() == 8, "count wrong after fill");

  // Pin the first three as the active working set (300 bytes pinned).
  for (int i = 0; i < 3; ++i) check(cache.pin(cid(i)) == CacheError::none, "pin failed");
  check(cache.pinned_bytes() == 300, "pinned bytes wrong");

  // Add five more 100-byte chunks. Each insert must evict an LRU UNPINNED
  // chunk; the three pinned chunks must survive and the cap must hold.
  for (int i = 8; i < 13; ++i) check(cache.put(cid(i), 100) == CacheError::none, "put under pressure failed");
  check(cache.used_bytes() <= 1000, "cap exceeded");
  for (int i = 0; i < 3; ++i) check(cache.is_pinned(cid(i)) && cache.contains(cid(i)), "pinned chunk was evicted");

  // At least one of the oldest unpinned chunks must be gone.
  check(!cache.contains(cid(3)) || !cache.contains(cid(4)), "no unpinned eviction happened");

  // Recency protects a chunk: access cid(5), then insert; cid(5) must stay
  // while an older unpinned chunk is evicted first.
  check(cache.access(cid(5)), "access of present chunk failed");
  check(cache.put(cid(100), 100) == CacheError::none, "put after access failed");
  check(cache.contains(cid(5)), "recently accessed chunk was evicted");

  // A pinned set larger than the cap is refused rather than silently dropped.
  ChunkCache tight(250, 200);
  check(tight.put(cid(0), 200, /*pin=*/true) == CacheError::none, "first pinned put failed");
  check(tight.put(cid(1), 200, /*pin=*/true) == CacheError::pinned_over_cap, "pinned set over cap accepted");
  check(tight.contains(cid(0)) && !tight.contains(cid(1)), "refused pin changed the cache");

  // Unpinning lets the previously pinned bytes be reclaimed.
  tight.unpin(cid(0));
  check(tight.pinned_bytes() == 0, "unpin did not reclaim pinned bytes");
  check(tight.put(cid(1), 200) == CacheError::none, "put after unpin failed");
  check(!tight.contains(cid(0)) && tight.contains(cid(1)), "unpinned chunk was not evictable");

  check(std::string(cache_error_name(CacheError::pinned_over_cap)) == "pinned_over_cap", "error name wrong");

  std::cout << "CLI-05 chunk cache LRU with pinned active chunks passed\n";
}
