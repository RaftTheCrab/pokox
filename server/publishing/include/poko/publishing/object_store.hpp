// PUB-04: content-addressed object storage for published artifacts. Objects
// are keyed by the SHA-256 of their bytes — 64 lowercase hex characters, the
// same form the update manifest and the chunk table use. A cid names bytes,
// so an object is written once and never edited: the same chunk arriving
// again (same bytes, any publish) dedupes to the first write, which is spec
// 15's "a shared UI kit or font subset is stored once". Dedupe hits are
// verified, not assumed: the existing bytes are re-hashed and only count as
// a hit when they really hash to the cid, so a corrupted or truncated
// object under an existing name is repaired by the next put instead of
// being trusted.
//
// The remote layout is the R2 bucket `poko-games` with the bare cid as the
// object key (`r2://poko-games/<cid>`); every object is immutable to the
// CDN (`immutable, max-age=31536000`) and range-readable for streamed
// audio. This module owns the store semantics against a local mirror root;
// the HTTP transport and account plumbing stay infrastructure outside it.
// The mirror shards objects by the first hex byte to keep directories
// small; on R2 the keys stay flat.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

enum class StoreError : std::uint8_t {
  none,
  invalid_cid,     // not 64 lowercase hex characters
  not_found,       // no object under that cid
  invalid_range,   // offset+length past the object's size
  hash_mismatch,   // stored bytes no longer hash to their cid
  too_large,       // put larger than the store's cap
  io_error,        // the filesystem refused a needed operation
};

[[nodiscard]] const char* store_error_name(StoreError error);

// R2 bucket and serving headers for published artifacts. Every object is
// CID-named bytes, so the CDN caches each one for a year and revalidates
// against an object that cannot change.
inline constexpr std::string_view kR2Bucket = "poko-games";
inline constexpr std::string_view kImmutableCacheControl = "immutable, max-age=31536000";
inline constexpr std::string_view kDefaultContentType = "application/octet-stream";

// `true` when `text` is exactly 64 lowercase hex characters.
[[nodiscard]] bool is_cid(std::string_view text);

// `r2://poko-games/<cid>`; empty when the cid is malformed.
[[nodiscard]] std::string r2_object_uri(std::string_view cid);

struct PutResult {
  std::string cid;  // lowercase sha256 hex of the bytes; empty when put failed
  std::uint64_t size = 0;
  bool deduped = false;  // true when a verified object already held these bytes
  StoreError error = StoreError::none;
};

struct ObjectHead {
  std::string cid;
  std::string content_type;
  std::uint64_t size = 0;
};

// Counters since the store was opened. `bytes_saved` is the payload size of
// every verified dedupe hit; `bytes_stored` is what was actually written.
struct StoreStats {
  std::uint64_t puts = 0;
  std::uint64_t deduped = 0;
  std::uint64_t bytes_stored = 0;
  std::uint64_t bytes_saved = 0;
};

struct ByteRange {
  std::uint64_t offset = 0;
  std::uint64_t length = 0;
};

class ContentStore {
 public:
  // Matches the 64 MiB single-asset cap the encoders enforce; a publish's
  // chunks are individually smaller, but nothing here needs a smaller cap.
  static constexpr std::uint64_t kDefaultMaxObjectBytes = std::uint64_t{64} << 20;

  explicit ContentStore(std::filesystem::path root,
                        std::uint64_t max_object_bytes = kDefaultMaxObjectBytes);

  // Stores bytes under their hash. Same bytes again return the same cid with
  // `deduped` set and write nothing; bytes whose object exists but no longer
  // hashes true are rewritten (a put is the repair path for a damaged
  // object). `content_type` is normalized (lowercased, parameters stripped)
  // and defaults to `kDefaultContentType`; it is metadata only and never
  // affects the cid.
  [[nodiscard]] PutResult put(std::span<const std::uint8_t> bytes, std::string_view content_type);

  [[nodiscard]] std::optional<ObjectHead> head(std::string_view cid) const;

  // Verified full read: the bytes are re-hashed and refused when they no
  // longer match the cid.
  [[nodiscard]] StoreError get(std::string_view cid, std::vector<std::uint8_t>& out) const;

  // Range read for streaming (spec 15: audio chunks stream by range). A
  // range read serves the window as stored; integrity is checked on the
  // full `get` and by `verify_all`, and the manifest's cid lets a client
  // verify what it fetched.
  [[nodiscard]] StoreError get_range(std::string_view cid, ByteRange range,
                                     std::vector<std::uint8_t>& out) const;

  // Sweeps the mirror: every object must hash to its name. Returns the
  // offending cids (empty when the store is intact). Metadata sidecars and
  // in-progress temporaries are not objects and are skipped only by name.
  [[nodiscard]] std::vector<std::string> verify_all() const;

  [[nodiscard]] const StoreStats& stats() const { return stats_; }
  [[nodiscard]] const std::filesystem::path& root() const { return root_; }

 private:
  std::filesystem::path object_path(std::string_view cid) const;
  std::filesystem::path meta_path(std::string_view cid) const;

  std::filesystem::path root_;
  std::uint64_t max_object_bytes_;
  StoreStats stats_{};
};

}  // namespace poko::publishing
