// VER-16: bounded edge-KV model for public WordKey lookups.
#pragma once

#include "poko/publishing/release_registry.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace poko::publishing {

struct WordKeyCacheLookup {
  bool cache_hit{false};
  std::optional<ReleaseRecord> release;
};

class WordKeyKvCache {
 public:
  explicit WordKeyKvCache(std::size_t capacity = 4096,
                          std::uint64_t ttl_seconds = 300)
      : capacity_(capacity == 0 ? 1 : capacity),
        ttl_seconds_(ttl_seconds == 0 ? 1 : ttl_seconds) {}

  [[nodiscard]] WordKeyCacheLookup resolve(const ReleaseRegistry& registry,
                                            std::string_view game_id,
                                            std::string_view word_key,
                                            std::uint64_t now) {
    const std::string key = composite(game_id, word_key);
    if (const auto it = entries_.find(key); it != entries_.end()) {
      if (now <= it->second.expires_at) {
        it->second.last_used = ++clock_;
        return {true, it->second.release};
      }
      entries_.erase(it);
    }

    std::optional<ReleaseRecord> found;
    for (const ReleaseRecord& release : registry.history(game_id)) {
      if (release.word_key == word_key) {
        found = release;
        break;
      }
    }
    insert(key, found, now);
    return {false, found};
  }

  void invalidate_game(std::string_view game_id) {
    const std::string prefix = std::string(game_id) + '\n';
    for (auto it = entries_.begin(); it != entries_.end();) {
      if (it->first.starts_with(prefix)) it = entries_.erase(it);
      else ++it;
    }
  }

  void invalidate(std::string_view game_id, std::string_view word_key) {
    entries_.erase(composite(game_id, word_key));
  }

  [[nodiscard]] std::size_t size() const { return entries_.size(); }
  [[nodiscard]] bool contains(std::string_view game_id,
                              std::string_view word_key) const {
    return entries_.contains(composite(game_id, word_key));
  }

 private:
  struct Entry {
    std::optional<ReleaseRecord> release;
    std::uint64_t expires_at{0};
    std::uint64_t last_used{0};
  };

  [[nodiscard]] static std::string composite(std::string_view game_id,
                                              std::string_view word_key) {
    std::string key(game_id);
    key.push_back('\n');
    key.append(word_key);
    return key;
  }

  void insert(std::string key, std::optional<ReleaseRecord> release,
              std::uint64_t now) {
    if (entries_.size() >= capacity_ && !entries_.contains(key)) {
      auto oldest = entries_.begin();
      for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->second.last_used < oldest->second.last_used) oldest = it;
      }
      entries_.erase(oldest);
    }
    const std::uint64_t expires =
        now > UINT64_MAX - ttl_seconds_ ? UINT64_MAX : now + ttl_seconds_;
    entries_[std::move(key)] = Entry{std::move(release), expires, ++clock_};
  }

  std::size_t capacity_;
  std::uint64_t ttl_seconds_;
  std::uint64_t clock_{0};
  std::unordered_map<std::string, Entry> entries_;
};

}  // namespace poko::publishing
