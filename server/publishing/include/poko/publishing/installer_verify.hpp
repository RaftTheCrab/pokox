// VER-11: installer signature and hash verification. A downloaded client
// installer (Windows .exe or Android .apk) installs only when the registry
// signature over its descriptor verifies AND the bytes match the signed size
// and SHA-256. Signature is checked first so an attacker-edited descriptor
// cannot steer the hash comparison. The signature primitive is injected: the
// Windows client plugs in the ECDSA P-256 verifier from poko/update, tests
// plug in an HMAC stand-in, and this module owns only the decision.
#pragma once

#include "poko/net/frame.hpp"  // net::Sha256 (NET-03)

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

struct InstallerDescriptor {
  std::string word;
  std::string word_key;      // 32 lowercase hex
  std::uint64_t position{0};
  std::string platform;      // "windows" or "android"
  std::uint64_t size{0};
  std::string sha256;        // 64 lowercase hex
  std::string registry_signature;
};

enum class InstallerVerifyError : std::uint8_t {
  none,
  malformed_descriptor,
  bad_signature,
  size_mismatch,
  hash_mismatch,
};

[[nodiscard]] inline const char* installer_verify_error_name(InstallerVerifyError error) {
  switch (error) {
    case InstallerVerifyError::none: return "none";
    case InstallerVerifyError::malformed_descriptor: return "malformed_descriptor";
    case InstallerVerifyError::bad_signature: return "bad_signature";
    case InstallerVerifyError::size_mismatch: return "size_mismatch";
    case InstallerVerifyError::hash_mismatch: return "hash_mismatch";
  }
  return "unknown";
}

// Returns true only when `signature` is a valid registry signature over
// `signed_text`.
using SignatureVerifier =
    std::function<bool(std::string_view signed_text, std::string_view signature)>;

[[nodiscard]] inline std::string installer_hex(std::span<const std::uint8_t> bytes) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes.size() * 2);
  for (const std::uint8_t byte : bytes) {
    out.push_back(kDigits[byte >> 4]);
    out.push_back(kDigits[byte & 0x0Fu]);
  }
  return out;
}

[[nodiscard]] inline std::string bytes_sha256_hex(std::span<const std::uint8_t> bytes) {
  net::Sha256 hash;
  if (!bytes.empty()) hash.update(bytes.data(), bytes.size());
  const std::vector<std::uint8_t> digest = hash.finish();
  return installer_hex(digest);
}

namespace installer_detail {
[[nodiscard]] inline bool lower_hex(std::string_view text, std::size_t size) {
  if (text.size() != size) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

[[nodiscard]] inline bool single_line(std::string_view text) {
  return !text.empty() && text.find('\n') == std::string_view::npos &&
         text.find('\r') == std::string_view::npos;
}
}  // namespace installer_detail

[[nodiscard]] inline bool well_formed(const InstallerDescriptor& d) {
  return installer_detail::single_line(d.word) &&
         installer_detail::lower_hex(d.word_key, 32) && d.position > 0 &&
         (d.platform == "windows" || d.platform == "android") && d.size > 0 &&
         installer_detail::lower_hex(d.sha256, 64) && !d.registry_signature.empty();
}

// Canonical bytes the registry signs. Every field that affects what gets
// installed is inside the signature, including the platform, so an APK
// descriptor cannot be replayed for the Windows installer.
[[nodiscard]] inline std::string installer_signed_text(const InstallerDescriptor& d) {
  std::string text = "poko-installer 1\nword ";
  text.append(d.word);
  text.append("\nword_key ");
  text.append(d.word_key);
  text.append("\nposition ");
  text.append(std::to_string(d.position));
  text.append("\nplatform ");
  text.append(d.platform);
  text.append("\nsize ");
  text.append(std::to_string(d.size));
  text.append("\nsha256 ");
  text.append(d.sha256);
  text.push_back('\n');
  return text;
}

[[nodiscard]] inline InstallerVerifyError verify_installer(const InstallerDescriptor& descriptor,
                                                         std::span<const std::uint8_t> bytes,
                                                         const SignatureVerifier& verifier) {
  if (!well_formed(descriptor)) return InstallerVerifyError::malformed_descriptor;
  if (!verifier ||
      !verifier(installer_signed_text(descriptor), descriptor.registry_signature)) {
    return InstallerVerifyError::bad_signature;
  }
  if (bytes.size() != descriptor.size) return InstallerVerifyError::size_mismatch;
  if (bytes_sha256_hex(bytes) != descriptor.sha256) return InstallerVerifyError::hash_mismatch;
  return InstallerVerifyError::none;
}

// The install gate: anything other than a full pass keeps the current build.
[[nodiscard]] inline bool should_install(InstallerVerifyError error) {
  return error == InstallerVerifyError::none;
}

}  // namespace poko::publishing
