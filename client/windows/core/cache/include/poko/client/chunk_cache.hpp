// CLI-05: client chunk cache capped at 8 GiB with LRU eviction (spec 14). A
// chunk is named by its CID (64 lowercase hex), so its bytes and size are
// immutable: a repeated put only refreshes recency. Eviction removes the
// least-recently-used UNPINNED chunk; pinned chunks are the active game's
// working set and are never evicted ("evict texture cache then chunk cache,
// never active game chunks"). The only refusal under pressure is a pinned set
// that alone exceeds the cap, which the caller must resolve by unpinning.
#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <string>
#include <string_view>
#include <unordered_map>

namespace poko::client {

inline constexpr std::uint64_t kChunkCacheCapBytes = std::uint64_t{8} << 30;  // 8 GiB
inline constexpr std::uint64_t kMaxChunkBytes = std::uint64_t{50} << 20;       // 50 MB chunk cap

enum class CacheError : std::uint8_t {
  none,
  invalid_cid,
  invalid_size,
  chunk_too_large,
  pinned_over_cap,  // the pinned working set plus this chunk would exceed the cap
};

[[nodiscard]] inline const char* cache_error_name(CacheError error) {
  switch (error) {
    case CacheError::none: return "none";
    case CacheError::invalid_cid: return "invalid_cid";
    case CacheError::invalid_size: return "invalid_size";
    case CacheError::chunk_too_large: return "chunk_too_large";
    case CacheError::pinned_over_cap: return "pinned_over_cap";
  }
  return "unknown";
}

namespace cache_detail {
[[nodiscard]] inline bool is_cid(std::string_view text) {
  if (text.size() != 64) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
}  // namespace cache_detail

class ChunkCache {
 public:
  explicit ChunkCache(std::uint64_t cap_bytes = kChunkCacheCapBytes,
                      std::uint64_t max_chunk_bytes = kMaxChunkBytes)
      : cap_(cap_bytes), max_chunk_(max_chunk_bytes) {}

  // Inserts a chunk, evicting LRU unpinned chunks until it fits. An existing
  // CID only moves to the front (and is pinned if requested). Refused only
  // when even evicting every unpinned chunk cannot free enough room, which
  // means the pinned set itself is too large.
  CacheError put(std::string_view cid, std::uint64_t size, bool pin = false) {
    if (!cache_detail::is_cid(cid)) return CacheError::invalid_cid;
    if (size == 0) return CacheError::invalid_size;
    if (size > max_chunk_) return CacheError::chunk_too_large;

    std::string key(cid);
    auto it = map_.find(key);
    if (it != map_.end()) {
      touch(it->second.order_it, key);
      if (pin && !it->second.pinned) {
        it->second.pinned = true;
        pinned_bytes_ += it->second.size;
      }
      return CacheError::none;
    }

    const std::uint64_t prospective_pinned = pinned_bytes_ + (pin ? size : 0);
    if (prospective_pinned > cap_) return CacheError::pinned_over_cap;
    if (!ensure_room(size)) return CacheError::pinned_over_cap;

    order_.push_front(key);
    map_.emplace(key, Entry{size, pin, order_.begin()});
    used_ += size;
    if (pin) pinned_bytes_ += size;
    return CacheError::none;
  }

  // Marks an existing chunk as part of the active working set.
  CacheError pin(std::string_view cid) {
    auto it = map_.find(std::string(cid));
    if (it == map_.end()) return CacheError::invalid_cid;
    if (it->second.pinned) return CacheError::none;
    if (pinned_bytes_ + it->second.size > cap_) return CacheError::pinned_over_cap;
    it->second.pinned = true;
    pinned_bytes_ += it->second.size;
    return CacheError::none;
  }

  // Releases a chunk so it can be evicted again.
  void unpin(std::string_view cid) {
    auto it = map_.find(std::string(cid));
    if (it == map_.end() || !it->second.pinned) return;
    it->second.pinned = false;
    pinned_bytes_ -= it->second.size;
  }

  // Marks a chunk recently used without changing the cache contents.
  bool access(std::string_view cid) {
    auto it = map_.find(std::string(cid));
    if (it == map_.end()) return false;
    touch(it->second.order_it, it->first);
    return true;
  }

  [[nodiscard]] bool contains(std::string_view cid) const {
    return map_.find(std::string(cid)) != map_.end();
  }

  [[nodiscard]] bool is_pinned(std::string_view cid) const {
    auto it = map_.find(std::string(cid));
    return it != map_.end() && it->second.pinned;
  }

  [[nodiscard]] std::uint64_t used_bytes() const { return used_; }
  [[nodiscard]] std::uint64_t pinned_bytes() const { return pinned_bytes_; }
  [[nodiscard]] std::uint64_t cap_bytes() const { return cap_; }
  [[nodiscard]] std::size_t count() const { return map_.size(); }

 private:
  struct Entry {
    std::uint64_t size = 0;
    bool pinned = false;
    std::list<std::string>::iterator order_it;
  };

  void touch(std::list<std::string>::iterator order_it, const std::string& key) {
    order_.erase(order_it);
    order_.push_front(key);
    map_[key].order_it = order_.begin();
  }

  // Evicts LRU unpinned chunks (from the back) until `incoming` fits. Returns
  // false when only pinned chunks remain and the chunk still will not fit.
  bool ensure_room(std::uint64_t incoming) {
    while (used_ + incoming > cap_) {
      bool evicted = false;
      for (auto lit = order_.end(); lit != order_.begin();) {
        --lit;
        auto m = map_.find(*lit);
        if (!m->second.pinned) {
          used_ -= m->second.size;
          order_.erase(lit);
          map_.erase(m);
          evicted = true;
          break;
        }
      }
      if (!evicted) return false;
    }
    return true;
  }

  std::uint64_t cap_;
  std::uint64_t max_chunk_;
  std::uint64_t used_ = 0;
  std::uint64_t pinned_bytes_ = 0;
  std::list<std::string> order_;  // front = most recently used
  std::unordered_map<std::string, Entry> map_;
};

}  // namespace poko::client
