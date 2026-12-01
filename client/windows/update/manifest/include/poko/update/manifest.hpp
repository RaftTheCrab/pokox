#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace poko::update {

// CLI-01: boot reads a staged update manifest before launching anything. The
// manifest is signed with ECDSA P-256 over its canonical text (the bytes up to
// the `sig` line), and the payload it names must match its size and SHA-256.
// Any failure — unreadable, malformed, bad signature, missing or altered
// payload, not a newer version — makes `plan_boot` keep the current install.
// The patcher that downloads and applies payloads is CLI-04; this module owns
// the decision and its failure reasons.

enum class ManifestError : std::uint8_t {
  none,
  unreadable,
  too_large,
  malformed,
  unsupported_schema,
  invalid_version,
  invalid_size,
  invalid_hash,
  invalid_signature,
  unsafe_payload_path,
  bad_signature,
  payload_missing,
  payload_size_mismatch,
  payload_hash_mismatch,
  not_newer,
};

[[nodiscard]] const char* manifest_error_name(ManifestError error);

// Raw P-256 public key coordinates (X then Y, 32 bytes each). Production boots
// embed the release key; tests generate an ephemeral pair.
struct TrustAnchor {
  std::array<std::uint8_t, 64> xy{};

  [[nodiscard]] bool empty() const;
};

struct Manifest {
  std::string version;
  std::string payload;
  std::uint64_t size = 0;
  std::string sha256;
  std::string signature;
  std::string signed_text;
};

struct ManifestParse {
  std::optional<Manifest> manifest;
  ManifestError error = ManifestError::none;

  [[nodiscard]] bool ok() const { return manifest.has_value(); }
};

// Parses the canonical text form:
//
//   poko-update 1
//   version 1.4.2
//   payload bin/game.pmes
//   size 1048576
//   sha256 <64 lowercase hex>
//   sig <128 lowercase hex>
//
// CRLF line endings are normalized before the signed text is rebuilt. Limits:
// 64 KiB of text, a 4-component numeric version, a payload path relative to the
// staged directory (no absolute path, no `..` component).
[[nodiscard]] ManifestParse parse_manifest(std::string_view text);

// Verifies the ECDSA P-256 signature over `manifest.signed_text`.
[[nodiscard]] bool verify_signature(const Manifest& manifest, const TrustAnchor& anchor);

// Checks the staged payload's existence, size and SHA-256.
[[nodiscard]] ManifestError verify_payload(const Manifest& manifest,
                                           const std::filesystem::path& payload_path);

// Canonical signed text for the given fields: the bytes from `poko-update 1`
// through the `sha256` line, ending in a newline (the `sig` line is appended by
// the signer). PUB-01's tool uses this so its output parses and verifies with
// the code above.
[[nodiscard]] std::string manifest_signed_text(std::string_view version,
                                               std::string_view payload,
                                               std::uint64_t size,
                                               std::string_view sha256);

// Lowercase SHA-256 hex of a file; empty when the file cannot be read.
[[nodiscard]] std::string file_sha256_hex(const std::filesystem::path& path);

enum class BootChoice { current, staged };

struct BootPlan {
  BootChoice choice = BootChoice::current;
  ManifestError reason = ManifestError::none;
  std::string version;
  std::filesystem::path payload;
};

// Reads `staged_dir/manifest.txt` and returns the install to boot. `staged` is
// returned only for a correctly signed, newer, intact manifest; every other
// outcome is `current` with the rejection reason. A corrupt patch therefore
// falls back without touching the running install.
[[nodiscard]] BootPlan plan_boot(const std::filesystem::path& staged_dir,
                                 const TrustAnchor& anchor,
                                 std::string_view current_version);

}  // namespace poko::update
