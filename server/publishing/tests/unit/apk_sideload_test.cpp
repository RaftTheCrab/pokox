#include "poko/publishing/apk_sideload.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-14 failed: " << message << '\n';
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

const std::string kSigner =
    "a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4e5f60718293a4b5c6d7e8f90";

std::vector<std::uint8_t> apk_bytes() {
  std::vector<std::uint8_t> bytes(8192);
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    bytes[i] = static_cast<std::uint8_t>((i * 17u + 3u) & 0xFFu);
  }
  return bytes;
}

ApkDescriptor descriptor_for(const std::vector<std::uint8_t>& bytes, std::string platform) {
  ApkDescriptor d;
  d.installer.word = "WobblyMango";
  d.installer.word_key = "0123456789abcdef0123456789abcdef";
  d.installer.position = 9;
  d.installer.platform = std::move(platform);
  d.installer.size = bytes.size();
  d.installer.sha256 = bytes_sha256_hex(bytes);
  d.installer.registry_signature = sign(installer_signed_text(d.installer));
  d.package_name = "com.poko.client";
  d.version_code = 42;
  d.min_sdk = 30;
  d.signer_sha256 = kSigner;
  d.abis = {"arm64-v8a", "x86_64"};
  return d;
}

DeviceState android11_fresh() {
  DeviceState s;
  s.sdk_int = 30;
  s.abi = "arm64-v8a";
  s.install_unknown_apps_allowed = true;
  s.installed = false;
  s.free_bytes = 1u << 20;
  return s;
}

DeviceState android11_with_older_build() {
  DeviceState s = android11_fresh();
  s.installed = true;
  s.installed_package = "com.poko.client";
  s.installed_version_code = 41;
  s.installed_signer_sha256 = kSigner;
  return s;
}
}  // namespace

int main() {
  const auto bytes = apk_bytes();
  const ApkDescriptor good = descriptor_for(bytes, "android");

  // Acceptance: installs on Android 11.
  {
    const SideloadPlan plan = plan_sideload(good, android11_fresh(), bytes, verify);
    check(plan.error == SideloadError::none, "fresh Android 11 install refused");
    check(should_sideload(plan), "fresh Android 11 install not planned");
    check(!plan.update, "fresh install reported as update");
    check(plan.required_bytes == bytes.size() * kSideloadStorageFactor,
          "required bytes do not include the installer's staged copy");
    check(plan.session_label == "com.poko.client@WobblyMango+9.42", "session label drifted");
  }

  // Updating an older build with the same signer is an update, not a fresh install.
  {
    const SideloadPlan plan = plan_sideload(good, android11_with_older_build(), bytes, verify);
    check(plan.error == SideloadError::none, "same-signer update refused");
    check(plan.update, "update not reported as update");
  }

  // Android 10 is below the floor even when the APK's own minSdk would allow it.
  {
    auto lenient = good;
    lenient.min_sdk = 29;
    lenient.installer.registry_signature = sign(installer_signed_text(lenient.installer));
    DeviceState device = android11_fresh();
    device.sdk_int = 29;
    check(plan_sideload(lenient, device, bytes, verify).error == SideloadError::sdk_too_old,
          "Android 10 accepted");
  }

  // The APK's own minSdk still binds above the floor.
  {
    auto newer = good;
    newer.min_sdk = 33;
    DeviceState device = android11_fresh();
    check(plan_sideload(newer, device, bytes, verify).error == SideloadError::sdk_too_old,
          "APK minSdk above device SDK accepted");
  }

  // Device preconditions each name their own stage.
  {
    DeviceState device = android11_fresh();
    device.abi = "armeabi-v7a";
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::abi_unsupported,
          "unsupported ABI accepted");
  }
  {
    DeviceState device = android11_fresh();
    device.install_unknown_apps_allowed = false;
    const SideloadPlan plan = plan_sideload(good, device, bytes, verify);
    check(plan.error == SideloadError::unknown_sources_blocked, "missing permission accepted");
    check(std::string_view(sideload_user_message(plan.error)).find("unknown apps") !=
              std::string_view::npos,
          "permission refusal lacks a call to action");
  }
  {
    DeviceState device = android11_with_older_build();
    device.installed_package = "com.poko.other";
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::package_mismatch,
          "package identity mismatch accepted");
  }
  {
    DeviceState device = android11_with_older_build();
    device.installed_signer_sha256 =
        "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff";
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::signer_mismatch,
          "signer change accepted");
  }
  {
    DeviceState device = android11_with_older_build();
    device.installed_version_code = 42;
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::downgrade_blocked,
          "same version reinstall accepted");
    device.installed_version_code = 43;
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::downgrade_blocked,
          "downgrade accepted");
  }
  {
    DeviceState device = android11_fresh();
    device.free_bytes = bytes.size() * kSideloadStorageFactor - 1;
    const SideloadPlan plan = plan_sideload(good, device, bytes, verify);
    check(plan.error == SideloadError::insufficient_storage, "full storage accepted");
    check(!should_sideload(plan), "refused plan would sideload");
    device.free_bytes = bytes.size() * kSideloadStorageFactor;
    check(plan_sideload(good, device, bytes, verify).error == SideloadError::none,
          "exact storage headroom refused");
  }

  // Verification runs before any device check: a tampered APK on a perfect
  // device is refused, and the refusal is verification, not a device stage.
  {
    auto flipped = bytes;
    flipped[100] ^= 0x80;
    check(plan_sideload(good, android11_fresh(), flipped, verify).error ==
              SideloadError::verification_failed,
          "tampered APK reached device checks");
    DeviceState blocked = android11_fresh();
    blocked.install_unknown_apps_allowed = false;
    check(plan_sideload(good, blocked, flipped, verify).error ==
              SideloadError::verification_failed,
          "verification did not win over the permission refusal");
  }

  // A Windows descriptor can never be sideloaded as an APK.
  {
    const ApkDescriptor windows = descriptor_for(bytes, "windows");
    check(plan_sideload(windows, android11_fresh(), bytes, verify).error ==
              SideloadError::not_android_artifact,
          "Windows installer accepted as APK");
  }

  // Structural refusals.
  {
    auto bad = good;
    bad.package_name = "nodots";
    check(plan_sideload(bad, android11_fresh(), bytes, verify).error ==
              SideloadError::malformed_apk_descriptor,
          "package name without a dot accepted");
    bad = good;
    bad.abis.clear();
    check(plan_sideload(bad, android11_fresh(), bytes, verify).error ==
              SideloadError::malformed_apk_descriptor,
          "APK with no ABIs accepted");
    bad = good;
    bad.signer_sha256 = "ABCD";
    check(plan_sideload(bad, android11_fresh(), bytes, verify).error ==
              SideloadError::malformed_apk_descriptor,
          "malformed signer digest accepted");
    bad = good;
    bad.version_code = 0;
    check(plan_sideload(bad, android11_fresh(), bytes, verify).error ==
              SideloadError::malformed_apk_descriptor,
          "zero version code accepted");
  }

  // Error names are stable for logs.
  check(std::string_view(sideload_error_name(SideloadError::downgrade_blocked)) ==
            "downgrade_blocked",
        "error name drifted");

  std::cout << "VER-14 APK sideload flow installs on Android 11\n";
}
