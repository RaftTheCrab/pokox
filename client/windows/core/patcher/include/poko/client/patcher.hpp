// CLI-04: patcher with CID verify and resume (spec 14 "Catalog and patcher").
//
//   1. Compare the desired manifest CID list to the local cache
//   2. Diff into chunks to add, keep and remove
//   3. Download missing chunks, four connections
//   4. Verify SHA-256 against CID before writing
//   5. Stage then atomically swap into the version folder
//   6. On interruption resume from the chunk manifest; partial chunks are
//      redownloaded
//
// This header owns the state machine and the verify rule; the transport
// (HTTP through the Cloudflare edge) and the filesystem are injected so the
// resume property can be proven deterministically. A chunk becomes part of
// the staged set only after its bytes hash to the CID; the swap is
// permitted only when every desired chunk is verified. Interrupting at any
// point and resuming yields the same final set because a CID names fixed
// bytes and nothing is written before verification.
#pragma once

#include "poko/net/frame.hpp"  // net::Sha256 (NET-03)

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client {

inline constexpr std::size_t kPatcherConnections = 4;  // four concurrent downloads

enum class PatchError : std::uint8_t {
  none,
  invalid_cid,
  not_in_flight,      // completing a chunk that was never issued
  hash_mismatch,      // downloaded bytes do not hash to the CID
  incomplete,         // swap requested while chunks are still missing
  already_swapped,
};

[[nodiscard]] inline const char* patch_error_name(PatchError error) {
  switch (error) {
    case PatchError::none: return "none";
    case PatchError::invalid_cid: return "invalid_cid";
    case PatchError::not_in_flight: return "not_in_flight";
    case PatchError::hash_mismatch: return "hash_mismatch";
    case PatchError::incomplete: return "incomplete";
    case PatchError::already_swapped: return "already_swapped";
  }
  return "unknown";
}

namespace patcher_detail {
[[nodiscard]] inline bool is_cid(std::string_view text) {
  if (text.size() != 64) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

[[nodiscard]] inline std::string sha256_hex(std::span<const std::uint8_t> bytes) {
  net::Sha256 hash;
  if (!bytes.empty()) hash.update(bytes.data(), bytes.size());
  const std::vector<std::uint8_t> digest = hash.finish();
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (const std::uint8_t b : digest) {
    out.push_back(kDigits[b >> 4]);
    out.push_back(kDigits[b & 0x0Fu]);
  }
  return out;
}
}  // namespace patcher_detail

// Step 2: the diff between desired and cached.
struct PatchDiff {
  std::vector<std::string> add;     // desired, not cached (sorted)
  std::vector<std::string> keep;    // desired and cached (sorted)
  std::vector<std::string> remove;  // cached, not desired (sorted)
};

[[nodiscard]] inline PatchDiff diff_chunks(std::vector<std::string> desired,
                                           std::vector<std::string> cached) {
  std::sort(desired.begin(), desired.end());
  desired.erase(std::unique(desired.begin(), desired.end()), desired.end());
  std::sort(cached.begin(), cached.end());
  cached.erase(std::unique(cached.begin(), cached.end()), cached.end());
  PatchDiff out;
  std::set_difference(desired.begin(), desired.end(), cached.begin(), cached.end(),
                      std::back_inserter(out.add));
  std::set_intersection(desired.begin(), desired.end(), cached.begin(), cached.end(),
                        std::back_inserter(out.keep));
  std::set_difference(cached.begin(), cached.end(), desired.begin(), desired.end(),
                      std::back_inserter(out.remove));
  return out;
}

// The resumable patch session for one version folder.
class PatchSession {
 public:
  // `desired` is the manifest's CID list; `cached` is what the local cache
  // already holds and has verified. Chunks in both are kept without download.
  PatchSession(const std::vector<std::string>& desired, const std::vector<std::string>& cached) {
    for (const auto& c : desired) {
      if (patcher_detail::is_cid(c)) desired_.insert(c);
    }
    for (const auto& c : cached) {
      if (desired_.count(c)) verified_.insert(c);
    }
    for (const auto& c : desired_) {
      if (!verified_.count(c)) pending_.insert(c);
    }
  }

  // Step 3: hands out up to four CIDs to download. Chunks already in flight
  // are not reissued; a resumed session (after `interrupt`) reissues them.
  [[nodiscard]] std::vector<std::string> next_downloads() {
    std::vector<std::string> out;
    for (const auto& c : pending_) {
      if (in_flight_.size() >= kPatcherConnections) break;
      if (in_flight_.count(c)) continue;
      in_flight_.insert(c);
      out.push_back(c);
    }
    return out;
  }

  // Step 4: a downloaded chunk. Verified bytes move the CID to the staged
  // set; a mismatch is refused, the CID stays pending and will be
  // redownloaded. Nothing is written before the hash matches.
  PatchError complete(std::string_view cid, std::span<const std::uint8_t> bytes) {
    const std::string key(cid);
    if (!in_flight_.count(key)) return PatchError::not_in_flight;
    in_flight_.erase(key);
    if (patcher_detail::sha256_hex(bytes) != key) {
      ++redownloads_;
      return PatchError::hash_mismatch;
    }
    pending_.erase(key);
    verified_.insert(key);
    return PatchError::none;
  }

  // Step 6: an interruption. Partial (in-flight) chunks are dropped and will
  // be redownloaded; verified chunks are kept because they are CID-named
  // bytes on disk already.
  void interrupt() {
    redownloads_ += in_flight_.size();
    in_flight_.clear();
  }

  [[nodiscard]] bool complete_set() const { return pending_.empty() && !desired_.empty(); }

  // Step 5: the atomic swap. Permitted only when every desired chunk is
  // verified, so a half-patched folder can never become the live version.
  PatchError swap() {
    if (swapped_) return PatchError::already_swapped;
    if (!complete_set()) return PatchError::incomplete;
    swapped_ = true;
    return PatchError::none;
  }

  [[nodiscard]] bool swapped() const { return swapped_; }
  [[nodiscard]] const std::set<std::string>& verified() const { return verified_; }
  [[nodiscard]] std::size_t pending_count() const { return pending_.size(); }
  [[nodiscard]] std::size_t in_flight_count() const { return in_flight_.size(); }
  [[nodiscard]] std::uint64_t redownloads() const { return redownloads_; }

 private:
  std::set<std::string> desired_;
  std::set<std::string> pending_;    // desired and not yet verified
  std::set<std::string> in_flight_;  // issued, not completed
  std::set<std::string> verified_;   // staged, hash matched
  std::uint64_t redownloads_ = 0;
  bool swapped_ = false;
};

}  // namespace poko::client
