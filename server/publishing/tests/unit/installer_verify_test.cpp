#include "poko/publishing/installer_verify.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-11 failed: " << message << '\n';
    std::exit(1);
  }
}

const std::vector<std::uint8_t> kRegistryKey{0x52, 0x45, 0x47, 0x49, 0x53, 0x54, 0x52, 0x59,
                                             0x2d, 0x4b, 0x45, 0x59, 0x2d, 0x76, 0x31, 0x00};

// HMAC stand-in for the registry signature; production injects ECDSA P-256.
std::string sign(std::string_view text) {
  const auto mac = poko::net::hmac_sha256(
      kRegistryKey, reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
  return installer_hex(mac);
}

bool verify(std::string_view text, std::string_view signature) { return sign(text) == signature; }

InstallerDescriptor descriptor_for(const std::vector<std::uint8_t>& bytes, std::string platform) {
  InstallerDescriptor d;
  d.word = "WobblyMango";
  d.word_key = "0123456789abcdef0123456789abcdef";
  d.position = 7;
  d.platform = std::move(platform);
  d.size = bytes.size();
  d.sha256 = bytes_sha256_hex(bytes);
  d.registry_signature = sign(installer_signed_text(d));
  return d;
}
}  // namespace

int main() {
  // FIPS 180-2 "abc" vector pins the portable SHA-256 used for installers.
  const std::vector<std::uint8_t> abc{'a', 'b', 'c'};
  check(bytes_sha256_hex(abc) ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "SHA-256 abc vector");

  std::vector<std::uint8_t> installer(4096);
  for (std::size_t i = 0; i < installer.size(); ++i) {
    installer[i] = static_cast<std::uint8_t>((i * 31u + 7u) & 0xFFu);
  }
  const InstallerDescriptor good = descriptor_for(installer, "windows");

  check(verify_installer(good, installer, verify) == InstallerVerifyError::none,
        "genuine installer rejected");
  check(should_install(verify_installer(good, installer, verify)), "genuine installer not installed");

  auto flipped = installer;
  flipped[1234] ^= 0x01;
  const auto flipped_result = verify_installer(good, flipped, verify);
  check(flipped_result == InstallerVerifyError::hash_mismatch, "one-bit flip not caught");
  check(!should_install(flipped_result), "tampered binary would install");

  auto truncated = installer;
  truncated.pop_back();
  check(verify_installer(good, truncated, verify) == InstallerVerifyError::size_mismatch,
        "truncated binary not caught");

  // Attacker swaps in their own binary and rewrites the descriptor hash but
  // cannot re-sign: the signature check must fire before the hash compare.
  auto forged = good;
  forged.sha256 = bytes_sha256_hex(flipped);
  check(verify_installer(forged, flipped, verify) == InstallerVerifyError::bad_signature,
        "unsigned descriptor edit accepted");

  // An APK descriptor cannot be replayed for the Windows installer.
  auto replay = descriptor_for(installer, "android");
  replay.platform = "windows";
  check(verify_installer(replay, installer, verify) == InstallerVerifyError::bad_signature,
        "cross-platform signature replay accepted");

  check(verify_installer(good, installer, SignatureVerifier{}) ==
            InstallerVerifyError::bad_signature,
        "missing verifier treated as pass");

  auto injected = good;
  injected.word = "Wobbly\nsha256 deadbeef";
  check(verify_installer(injected, installer, verify) ==
            InstallerVerifyError::malformed_descriptor,
        "newline injection into signed text accepted");

  auto bad_platform = good;
  bad_platform.platform = "linux";
  check(verify_installer(bad_platform, installer, verify) ==
            InstallerVerifyError::malformed_descriptor,
        "unknown platform accepted");

  std::cout << "VER-11 installer signature and hash verification passed\n";
}
