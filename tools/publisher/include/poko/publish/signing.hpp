#pragma once

#include "poko/update/manifest.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publish {

// PUB-01: developer key generation and manifest signing. Keys are ECDSA P-256;
// `generate_key` returns the raw CNG private blob (for the developer's key
// file) and the public X/Y coordinates (the trust anchor a client embeds).
// Signing produces exactly the canonical text the CLI-01 verifier parses, so
// `sign_manifest` output passes `verify_signature` and `plan_boot`.
//
// This is a developer tool, not client code: a private key file is plaintext
// on the developer's machine and must never ship in a build.

struct DeveloperKey {
  std::array<std::uint8_t, 64> public_xy{};
  std::vector<std::uint8_t> private_blob;
};

[[nodiscard]] bool generate_key(DeveloperKey& key);

[[nodiscard]] bool save_key(const std::filesystem::path& path, const DeveloperKey& key);

// Reads a key file and re-derives the public coordinates from the private blob.
[[nodiscard]] std::optional<DeveloperKey> load_key(const std::filesystem::path& path);

// 128 lowercase hex characters (X then Y).
[[nodiscard]] std::string public_key_hex(const DeveloperKey& key);

// Hashes and sizes `payload_file`, builds the canonical manifest text, signs
// it, and returns the full manifest including the `sig` line. Empty when the
// payload is unreadable, a field is invalid, or signing fails.
[[nodiscard]] std::optional<std::string> sign_manifest(const DeveloperKey& key,
                                                       std::string_view version,
                                                       std::string_view payload_relative,
                                                       const std::filesystem::path& payload_file);

}  // namespace poko::publish
