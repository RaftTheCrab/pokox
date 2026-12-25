// AST-06: chunk packer and CID table (spec 15 "Chunk packing").
//
//   pkx/
//     manifest.cbor
//     chunks/<cid>.chunk
//     debug/                # not shipped
//
// "Chunk table declares cid, type, size, sceneTags, priority. sceneTags
// enable fetching only chunks for the current scene. priority drives
// download order. Chunks dedupe globally by CID in R2; a shared UI kit or
// font subset is stored once."
//
// This module owns the table, not the transport. Four properties:
//
//   1. A CID names bytes, so adding the same cid twice stores one row. The
//      second add MERGES scene tags (the same font subset used by two
//      scenes belongs to both) and keeps the strongest priority, but a
//      conflicting size or type is a hard error: two different payloads
//      cannot share a cid, so that means the caller computed one wrong.
//
//   2. An UNTAGGED chunk is global: every scene selects it. That is how a
//      shared UI kit is reachable without naming every scene.
//
//   3. Selection for a scene returns the global chunks plus the ones tagged
//      with that scene, never another scene's exclusive assets.
//
//   4. Download order is total and deterministic: priority first (critical
//      before high before normal before low), then smaller first so the
//      scene becomes playable sooner, then cid as the final tiebreak. Two
//      machines fetch the same scene in the same sequence.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::resource {

// Spec 15 limits: "2,000 chunks/game", "Chunk 1-8 MB typical, 50 MB cap".
inline constexpr std::size_t kMaxChunksPerGame = 2000;
inline constexpr std::uint64_t kMaxChunkBytes = std::uint64_t{50} << 20;
inline constexpr std::size_t kMaxSceneTagsPerChunk = 64;

enum class ChunkError : std::uint8_t {
  none,
  invalid_cid,       // not 64 lowercase hex characters
  invalid_size,      // zero, or over the 50 MB chunk cap
  invalid_scene_tag, // empty tag
  too_many_tags,
  table_full,        // over 2,000 chunks
  conflicting_entry, // same cid, different size or type
};

[[nodiscard]] inline const char* chunk_error_name(ChunkError error) {
  switch (error) {
    case ChunkError::none: return "none";
    case ChunkError::invalid_cid: return "invalid_cid";
    case ChunkError::invalid_size: return "invalid_size";
    case ChunkError::invalid_scene_tag: return "invalid_scene_tag";
    case ChunkError::too_many_tags: return "too_many_tags";
    case ChunkError::table_full: return "table_full";
    case ChunkError::conflicting_entry: return "conflicting_entry";
  }
  return "unknown";
}

enum class ChunkType : std::uint8_t { texture, audio, mesh, font, script, scene, data };

[[nodiscard]] inline const char* chunk_type_name(ChunkType type) {
  switch (type) {
    case ChunkType::texture: return "texture";
    case ChunkType::audio: return "audio";
    case ChunkType::mesh: return "mesh";
    case ChunkType::font: return "font";
    case ChunkType::script: return "script";
    case ChunkType::scene: return "scene";
    case ChunkType::data: return "data";
  }
  return "unknown";
}

// Lower value downloads first.
enum class ChunkPriority : std::uint8_t { critical = 0, high = 1, normal = 2, low = 3 };

[[nodiscard]] inline const char* chunk_priority_name(ChunkPriority priority) {
  switch (priority) {
    case ChunkPriority::critical: return "critical";
    case ChunkPriority::high: return "high";
    case ChunkPriority::normal: return "normal";
    case ChunkPriority::low: return "low";
  }
  return "unknown";
}

struct ChunkEntry {
  std::string cid;
  ChunkType type = ChunkType::data;
  std::uint64_t size = 0;
  std::set<std::string> scene_tags;  // empty means global
  ChunkPriority priority = ChunkPriority::normal;

  [[nodiscard]] bool is_global() const { return scene_tags.empty(); }
};

struct AddResult {
  ChunkError error = ChunkError::none;
  bool deduped = false;  // the cid was already in the table

  [[nodiscard]] bool ok() const { return error == ChunkError::none; }
};

namespace chunk_detail {
[[nodiscard]] inline bool is_cid(std::string_view text) {
  if (text.size() != 64) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
}  // namespace chunk_detail

class ChunkTable {
 public:
  // Adds (or merges) one chunk. Scene tags accumulate across adds and the
  // strongest priority wins, because the same bytes serving a critical
  // scene must not be downgraded by a later low-priority reference.
  AddResult add(std::string_view cid, ChunkType type, std::uint64_t size,
                const std::vector<std::string>& scene_tags,
                ChunkPriority priority = ChunkPriority::normal) {
    AddResult out;
    if (!chunk_detail::is_cid(cid)) {
      out.error = ChunkError::invalid_cid;
      return out;
    }
    if (size == 0 || size > kMaxChunkBytes) {
      out.error = ChunkError::invalid_size;
      return out;
    }
    if (scene_tags.size() > kMaxSceneTagsPerChunk) {
      out.error = ChunkError::too_many_tags;
      return out;
    }
    for (const std::string& tag : scene_tags) {
      if (tag.empty()) {
        out.error = ChunkError::invalid_scene_tag;
        return out;
      }
    }

    const std::string key(cid);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
      // A cid names bytes. Same cid with a different size or type means the
      // caller hashed something other than what it is describing.
      if (it->second.size != size || it->second.type != type) {
        out.error = ChunkError::conflicting_entry;
        return out;
      }

      // Validate a duplicate merge before changing the live row. A failed
      // add is transactional: the tags, priority and counters stay exactly
      // as they were.
      std::set<std::string> merged_tags = it->second.scene_tags;
      if (!it->second.is_global()) {
        if (scene_tags.empty()) {
          merged_tags.clear();
        } else {
          merged_tags.insert(scene_tags.begin(), scene_tags.end());
          if (merged_tags.size() > kMaxSceneTagsPerChunk) {
            out.error = ChunkError::too_many_tags;
            return out;
          }
        }
      }

      out.deduped = true;
      it->second.scene_tags = std::move(merged_tags);
      if (static_cast<std::uint8_t>(priority) < static_cast<std::uint8_t>(it->second.priority)) {
        it->second.priority = priority;
      }
      ++dedupe_hits_;
      bytes_saved_ += size;
      return out;
    }

    if (entries_.size() >= kMaxChunksPerGame) {
      out.error = ChunkError::table_full;
      return out;
    }
    ChunkEntry entry;
    entry.cid = key;
    entry.type = type;
    entry.size = size;
    entry.priority = priority;
    for (const std::string& tag : scene_tags) entry.scene_tags.insert(tag);
    entries_.emplace(key, std::move(entry));
    total_bytes_ += size;
    return out;
  }

  [[nodiscard]] bool contains(std::string_view cid) const {
    return entries_.find(std::string(cid)) != entries_.end();
  }

  [[nodiscard]] const ChunkEntry* find(std::string_view cid) const {
    auto it = entries_.find(std::string(cid));
    return it == entries_.end() ? nullptr : &it->second;
  }

  // Every chunk a scene needs: the globals plus the ones tagged for it.
  [[nodiscard]] std::vector<ChunkEntry> select_scene(std::string_view scene) const {
    std::vector<ChunkEntry> out;
    const std::string key(scene);
    for (const auto& [cid, entry] : entries_) {
      if (entry.is_global() || entry.scene_tags.count(key) != 0) out.push_back(entry);
    }
    return out;
  }

  // Scene selection in fetch order: priority, then smallest first, then cid.
  [[nodiscard]] std::vector<ChunkEntry> download_order(std::string_view scene) const {
    std::vector<ChunkEntry> out = select_scene(scene);
    std::sort(out.begin(), out.end(), [](const ChunkEntry& a, const ChunkEntry& b) {
      if (a.priority != b.priority) {
        return static_cast<std::uint8_t>(a.priority) < static_cast<std::uint8_t>(b.priority);
      }
      if (a.size != b.size) return a.size < b.size;
      return a.cid < b.cid;
    });
    return out;
  }

  [[nodiscard]] std::uint64_t scene_bytes(std::string_view scene) const {
    std::uint64_t total = 0;
    for (const ChunkEntry& entry : select_scene(scene)) total += entry.size;
    return total;
  }

  // Every scene tag in the pack, sorted. Globals contribute nothing.
  [[nodiscard]] std::vector<std::string> scenes() const {
    std::set<std::string> unique;
    for (const auto& [cid, entry] : entries_) {
      for (const std::string& tag : entry.scene_tags) unique.insert(tag);
    }
    return std::vector<std::string>(unique.begin(), unique.end());
  }

  [[nodiscard]] std::size_t size() const { return entries_.size(); }
  [[nodiscard]] std::uint64_t total_bytes() const { return total_bytes_; }
  [[nodiscard]] std::uint64_t dedupe_hits() const { return dedupe_hits_; }
  // Bytes a naive packer would have written again for repeated cids.
  [[nodiscard]] std::uint64_t bytes_saved() const { return bytes_saved_; }

  // Canonical rows, cid-ordered: what manifest.cbor serializes.
  [[nodiscard]] std::vector<ChunkEntry> rows() const {
    std::vector<ChunkEntry> out;
    out.reserve(entries_.size());
    for (const auto& [cid, entry] : entries_) out.push_back(entry);
    return out;
  }

 private:
  std::map<std::string, ChunkEntry> entries_;  // ordered: canonical output
  std::uint64_t total_bytes_ = 0;
  std::uint64_t dedupe_hits_ = 0;
  std::uint64_t bytes_saved_ = 0;
};

}  // namespace poko::resource
