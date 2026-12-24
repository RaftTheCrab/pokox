// AST-08: CDN caching and global CID dedupe (spec 15 "CDN and caching").
//
// "Cloudflare fronts R2. CID-named chunks are immutable:
//  Cache-Control: immutable, max-age=31536000. A game update changes only
//  the chunks whose bytes changed. R2 zero egress; Cloudflare cache reduces
//  origin hits. Range requests supported for streaming audio."
//
// "Chunks dedupe globally by CID in R2; a shared UI kit or font subset is
//  stored once."
//
// What this module owns:
//
//   1. The fixed CDN constants: bucket, cache header, content type. These
//      are const, not config, because a CID-named byte stream is immutable
//      by definition and no caller may weaken that.
//
//   2. The multi-game dedupe ledger: a CID added by two games creates one
//      R2 object referenced by two game rows. The object's byte count is
//      counted once. Removing a game unreferences its CIDs; a CID with
//      no remaining references becomes eligible for GC.
//
//   3. The delta between two version manifests: only the CIDs that
//      changed need new R2 puts; unchanged CIDs keep the year-long cache
//      warm and cost nothing on R2.
//
//   4. The cache efficiency metrics: how many bytes are warmed by existing
//      references, how much GC-eligible storage is pending cleanup.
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

// Fixed CDN constants. Never config: a CID names bytes.
inline constexpr std::string_view kCdnBucket = "poko-games";
inline constexpr std::string_view kCdnCacheControl = "immutable, max-age=31536000";
inline constexpr std::string_view kCdnDefaultContentType = "application/octet-stream";
inline constexpr std::string_view kCdnObjectUriPrefix = "r2://poko-games/";
inline constexpr std::string_view kCdnPublicUrlPrefix = "https://cdn.poko.gg/";

enum class CdnError : std::uint8_t {
  none,
  invalid_cid,
  invalid_size,
  conflicting_object, // same cid, different size claimed by a second game
  unknown_game,
  unknown_cid,
};

[[nodiscard]] inline const char* cdn_error_name(CdnError error) {
  switch (error) {
    case CdnError::none: return "none";
    case CdnError::invalid_cid: return "invalid_cid";
    case CdnError::invalid_size: return "invalid_size";
    case CdnError::conflicting_object: return "conflicting_object";
    case CdnError::unknown_game: return "unknown_game";
    case CdnError::unknown_cid: return "unknown_cid";
  }
  return "unknown";
}

namespace cdn_detail {
[[nodiscard]] inline bool is_cid(std::string_view text) {
  if (text.size() != 64) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
}  // namespace cdn_detail

// r2://poko-games/<cid>; empty on bad cid.
[[nodiscard]] inline std::string cdn_object_uri(std::string_view cid) {
  if (!cdn_detail::is_cid(cid)) return {};
  std::string out;
  out.reserve(kCdnObjectUriPrefix.size() + cid.size());
  out.append(kCdnObjectUriPrefix);
  out.append(cid);
  return out;
}

// https://cdn.poko.gg/<cid>; empty on bad cid.
[[nodiscard]] inline std::string cdn_public_url(std::string_view cid) {
  if (!cdn_detail::is_cid(cid)) return {};
  std::string out;
  out.reserve(kCdnPublicUrlPrefix.size() + cid.size());
  out.append(kCdnPublicUrlPrefix);
  out.append(cid);
  return out;
}

// A CID-named object in R2. `reference_count` is the number of live game
// versions that include this object; when it reaches zero the object is
// GC-eligible but not yet deleted.
struct CdnObject {
  std::string cid;
  std::uint64_t size = 0;
  std::set<std::string> game_refs;  // which game_ids reference this cid

  [[nodiscard]] std::size_t reference_count() const { return game_refs.size(); }
  [[nodiscard]] bool gc_eligible() const { return game_refs.empty(); }
};

struct AddObjectResult {
  CdnError error = CdnError::none;
  bool already_stored = false;  // object existed; bytes were NOT re-uploaded

  [[nodiscard]] bool ok() const { return error == CdnError::none; }
};

// The diff between two manifests for one game, used for a delta publish.
struct ManifestDelta {
  std::vector<std::string> to_put;    // new CIDs that need an R2 put
  std::vector<std::string> kept;      // unchanged CIDs; R2 object stays warm
  std::vector<std::string> released;  // removed CIDs; refcount decremented
};

// Overall ledger state for the whole CDN.
struct CdnStats {
  std::size_t total_objects = 0;
  std::uint64_t total_bytes = 0;
  std::uint64_t deduped_bytes = 0;  // bytes saved by cross-game dedupe
  std::size_t gc_eligible = 0;
  std::uint64_t gc_eligible_bytes = 0;
};

// The multi-game CID ledger. Each game is identified by an opaque string
// (the word_key or similar). An object in this ledger is a CID record with
// a ref-count across all games; it corresponds directly to one R2 object.
class CdnLedger {
 public:
  // Registers a game id so it can reference CIDs. No-op if already known.
  void register_game(std::string game_id) {
    games_.emplace(std::move(game_id));
  }

  // Claims that `game_id` includes a CID of `size` bytes. If the CID
  // already exists for another game, the ref-count grows and the bytes stay
  // at their original size (a CID names bytes, so a size conflict is a
  // caller bug). If this is the first claim, the object is recorded and must
  // be uploaded to R2 (`already_stored == false`).
  AddObjectResult add_object(std::string_view game_id, std::string_view cid,
                             std::uint64_t size) {
    AddObjectResult out;
    if (!cdn_detail::is_cid(cid)) {
      out.error = CdnError::invalid_cid;
      return out;
    }
    if (size == 0) {
      out.error = CdnError::invalid_size;
      return out;
    }
    if (games_.find(std::string(game_id)) == games_.end()) {
      out.error = CdnError::unknown_game;
      return out;
    }
    const std::string key(cid);
    auto it = objects_.find(key);
    if (it != objects_.end()) {
      if (it->second.size != size) {
        out.error = CdnError::conflicting_object;
        return out;
      }
      out.already_stored = true;
      const bool is_new_ref = it->second.game_refs.insert(std::string(game_id)).second;
      if (is_new_ref) deduped_bytes_ += size;
    } else {
      CdnObject obj;
      obj.cid = key;
      obj.size = size;
      obj.game_refs.insert(std::string(game_id));
      total_bytes_ += size;
      objects_.emplace(key, std::move(obj));
    }
    return out;
  }

  // Removes all references a game held. CIDs with no remaining refs are
  // GC-eligible but not deleted (the R2 lifecycle policy handles that).
  CdnError remove_game(std::string_view game_id) {
    const std::string key(game_id);
    if (games_.find(key) == games_.end()) return CdnError::unknown_game;
    for (auto& [cid, obj] : objects_) obj.game_refs.erase(key);
    games_.erase(key);
    return CdnError::none;
  }

  // Computes the delta between the previous manifest CIDs and the new ones.
  // Does NOT modify the ledger; the caller applies the result with add_object
  // and then remove_game/register_game as needed.
  [[nodiscard]] ManifestDelta manifest_delta(
      const std::vector<std::string>& previous,
      const std::vector<std::string>& updated) const {
    ManifestDelta delta;
    std::vector<std::string> prev_sorted = previous;
    std::vector<std::string> upd_sorted = updated;
    std::sort(prev_sorted.begin(), prev_sorted.end());
    prev_sorted.erase(std::unique(prev_sorted.begin(), prev_sorted.end()), prev_sorted.end());
    std::sort(upd_sorted.begin(), upd_sorted.end());
    upd_sorted.erase(std::unique(upd_sorted.begin(), upd_sorted.end()), upd_sorted.end());
    std::set_difference(upd_sorted.begin(), upd_sorted.end(),
                        prev_sorted.begin(), prev_sorted.end(),
                        std::back_inserter(delta.to_put));
    std::set_intersection(prev_sorted.begin(), prev_sorted.end(),
                          upd_sorted.begin(), upd_sorted.end(),
                          std::back_inserter(delta.kept));
    std::set_difference(prev_sorted.begin(), prev_sorted.end(),
                        upd_sorted.begin(), upd_sorted.end(),
                        std::back_inserter(delta.released));
    return delta;
  }

  [[nodiscard]] const CdnObject* find_object(std::string_view cid) const {
    auto it = objects_.find(std::string(cid));
    return it == objects_.end() ? nullptr : &it->second;
  }

  [[nodiscard]] CdnStats stats() const {
    CdnStats out;
    out.total_objects = objects_.size();
    out.total_bytes = total_bytes_;
    out.deduped_bytes = deduped_bytes_;
    for (const auto& [cid, obj] : objects_) {
      if (obj.gc_eligible()) {
        ++out.gc_eligible;
        out.gc_eligible_bytes += obj.size;
      }
    }
    return out;
  }

  [[nodiscard]] std::size_t game_count() const { return games_.size(); }

 private:
  std::set<std::string> games_;
  std::map<std::string, CdnObject> objects_;
  std::uint64_t total_bytes_ = 0;
  std::uint64_t deduped_bytes_ = 0;
};

}  // namespace poko::resource
