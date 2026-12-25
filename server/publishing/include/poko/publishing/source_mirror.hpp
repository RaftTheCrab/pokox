// PUB-09: the GitHub source mirror plan. Publishing stores a release's
// source in the PUB-04 content store; this module derives everything the
// mirror job needs to reflect that release onto GitHub: the release tag, the
// deterministic asset names, the release body and the workflow_dispatch
// payload that drives the tracked Actions template. It owns no network, no
// GitHub client and no clocks — the job in backend/jobs/mirrors consumes the
// plan, and doc 08's GitHub distribution rules (tag = the word; assets plus
// manifest and detached signature) are its contract.
//
// GitHub ref names are more restrictive than words: a word may contain '?' or
// '*', but a git ref may not, so the tag percent-encodes exactly the
// ref-unsafe characters ('%' first, then '?', '*', '[', ']', '^', '~', ':',
// '\', controls, space) plus the two ".." and ".lock" ref rules. Encoding is
// injective: two different words never collide into one tag, and
// decode_release_tag inverts encode_release_tag for every word this module
// encoded.
//
// PUB-08's rollback and generation bump do not touch the mirror: a rollback
// only moves the live pointer, and the mirror keeps every published word —
// the mirror has one release per published word, never per live word.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

// The largest tag this module emits. GitHub's ref limit is 255 bytes; the cap
// sits well below it so an oversized word fails deterministically with
// `tag_too_long` after at most a 96-byte word (288 bytes encoded) is refused.
inline constexpr std::size_t kMaxMirrorTagLength = 144;

enum class MirrorError : std::uint8_t {
  none,                 // the plan is complete
  invalid_word,         // empty, over 96 bytes, or not ref-encodable input
  invalid_cid,          // a cid is not 64 lowercase hex characters
  invalid_signature,    // the detached signature is not lowercase hex
  invalid_owner,        // the mirror owner or repository name is unusable
  tag_too_long,         // the encoded tag exceeds kMaxMirrorTagLength
};

[[nodiscard]] std::string_view name(MirrorError error);

// One plain-language sentence per error; empty for `none`.
[[nodiscard]] std::string_view studio_explanation(MirrorError error);

// The git-ref-safe tag for a word: '%' -> "%25", then each of '?', '*', '[',
// ']', '^', '~', ':', '\', ' ', and ASCII controls -> "%XX" uppercase hex.
[[nodiscard]] std::string encode_release_tag(std::string_view word);

// The inverse of encode_release_tag for anything it produced; nullopt on a
// value it did not produce (bad escapes, non-hex digits, leftover ref-unsafe
// characters).
[[nodiscard]] std::optional<std::string> decode_release_tag(std::string_view tag);

struct MirrorAsset {
  // Deterministic asset name, e.g. "SecretV1%3F.source".
  std::string name;
  // The PUB-04 content-store cid the job downloads from R2.
  std::string cid;
  std::uint64_t size{0};
};

// Everything one published release contributes to the mirror.
struct MirrorPlan {
  MirrorError error{MirrorError::none};
  std::string owner;        // mirror repository owner
  std::string repo;         // mirror repository name
  std::string game_id;
  std::string word;
  std::string tag;          // encode_release_tag(word)
  std::string title;        // the word, verbatim
  std::string body;         // deterministic, line-per-field release notes
  std::vector<MirrorAsset> assets;
  // workflow_dispatch inputs for the tracked Actions template, one JSON
  // object: owner, repo, tag, title, body, and every asset's name and cid.
  std::string dispatch_payload;

  [[nodiscard]] bool ok() const { return error == MirrorError::none; }
};

struct MirrorRequest {
  std::string owner;
  std::string repo;
  std::string game_id;
  std::string word;
  std::string source_cid;      // the .pkB source archive in the content store
  std::uint64_t source_size{0};
  std::string manifest_cid;    // the canonical CBOR manifest
  std::uint64_t manifest_size{0};
  std::string registry_sig;    // detached registry signature (lowercase hex)
  std::uint64_t position{0};
  std::uint64_t published_at{0};
};

// Builds the plan; the only failure modes are the field validations in
// MirrorError. Equal requests produce byte-identical plans: no clocks, no
// randomness, no locale.
[[nodiscard]] MirrorPlan plan_source_mirror(const MirrorRequest& request);

}  // namespace poko::publishing
