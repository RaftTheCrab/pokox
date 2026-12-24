// PUB-03: the server-side gate for POST /publish/submit. docs/plan/08 has the
// endpoint "verify the signature and the gates (capability audit, determinism
// lint)" before upload to R2 and the source mirror; the queue row's acceptance
// is "Each gate rejects crafted bad input". A submission is the developer-signed
// poko-update manifest (the CLI-01 canonical form) plus the staged payload and
// the mute project (manifest, sources, canonical lock).
//
// The gates re-run server-side from the raw submission through PUB-01's
// manifest crypto (poko::update) and the PUB-02 preflight (poko::mute); a
// client-produced report is never trusted. Gates run in order and the first
// failure wins: parse, signature, payload size limit, payload integrity,
// content-type sniffing and the archive-bomb check, submitted lock, build and
// lock verdict, then per-source determinism and the capability policy ceiling.
// Every rejection carries a machine reason (name) and a Studio explanation.
//
// Gates docs/plan/08 lists that this module cannot run yet: "recompile match"
// and the ".pkB protected-field policy" need the production .pkB format
// (mute/pkb_draft.hpp is explicitly not it), "schema and migrations" needs the
// release registry (PUB-05), and the "sandbox run for 1,000 generated ticks"
// needs the host simulation (program.hpp documents the current subset as not a
// security sandbox). The HTTP transport, R2 upload and GitHub source mirror are
// infrastructure outside this module.
#pragma once

#include "poko/mute/preflight.hpp"
#include "poko/update/manifest.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace poko::publishing {

enum class RejectionReason : std::uint8_t {
  none,                      // accepted
  malformed_manifest,        // the signed manifest text does not parse
  bad_signature,             // signature does not verify against the anchor
  payload_missing,           // the staged payload is unreadable
  payload_size_mismatch,     // staged payload size differs from the manifest
  payload_hash_mismatch,     // staged payload SHA-256 differs from the manifest
  build_failed,              // MUT-55 build error, including an unparseable source
  lock_mismatch,             // submitted mute.lock is missing or does not match
  determinism_failed,        // a determinism diagnostic on a submitted source
  capability_exceeds_policy, // a source's allow ceiling has bits outside policy
  payload_too_large,         // the staged payload exceeds policy.max_payload_bytes
  content_type_mismatch,     // declared content type disagrees with the sniffed magic
  forbidden_payload_type,    // the payload is an executable or a script, whatever it declares
  archive_bomb,              // an archive declares more bytes, entries or ratio than policy allows
  malformed_archive,         // the payload starts like an archive but its metadata is invalid
};

struct SubmissionDecision {
  bool accepted{false};
  RejectionReason reason{RejectionReason::malformed_manifest};
  std::string detail;              // deterministic context: gate, source, byte counts
  std::string studio_explanation;  // one plain-language sentence for the Studio UI
};

// Policy for one submission: no source may declare a capability bit outside
// the ceiling mask (MUT-36 masks; see program_capability_mask). The byte and
// archive limits are the submission gate's own defaults and are checked before
// any archive is unpacked.
struct SubmissionPolicy {
  std::uint32_t capability_ceiling{0};
  std::uint64_t max_payload_bytes{256ull * 1024 * 1024};        // 256 MiB
  std::uint64_t max_uncompressed_bytes{1024ull * 1024 * 1024};  // 1 GiB
  std::uint32_t max_archive_entries{100'000};
  std::uint32_t max_compression_ratio{200};                     // uncompressed:compressed
};

// Runs every gate over one submission in the order documented above.
// `declared_content_type` is the upload's Content-Type header; it must agree
// with the payload's magic bytes (ZIP and GZIP are the recognised containers).
// The same bytes always produce the same decision: no clocks, no randomness,
// no I/O beyond reading the staged payload.
[[nodiscard]] SubmissionDecision review_submission(
    std::string_view signed_manifest_text,
    const poko::update::TrustAnchor& anchor,
    const std::filesystem::path& payload_path,
    std::string_view declared_content_type,
    const poko::mute::Manifest& mute_manifest,
    std::span<const poko::mute::ProjectSource> sources,
    std::optional<std::string_view> expected_lock,
    const SubmissionPolicy& policy);

// Short lowercase snake_case name for every enumerator; "unknown" for a value
// outside the enum (never an empty view).
[[nodiscard]] std::string_view name(RejectionReason reason);

// One plain-language sentence per reason; empty for `none`. Never empty for a
// rejection, so every rejected submission can be explained in Studio.
[[nodiscard]] std::string_view studio_explanation(RejectionReason reason);

}  // namespace poko::publishing
