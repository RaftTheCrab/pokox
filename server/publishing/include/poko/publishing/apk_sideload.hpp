// VER-14: APK sideload flow. The PokoX Android client ships outside Play, so
// the updater has to satisfy every precondition Android's package installer
// enforces before it will accept a session. Doing that here, in one
// deterministic decision, means the client can explain a refusal ("storage is
// full", "turn on install unknown apps for PokoX") instead of surfacing an
// opaque INSTALL_FAILED_* code after the download already finished.
//
// Order is deliberate and fail-closed:
//   1. structural checks on the descriptor (nothing unsigned steers the rest)
//   2. VER-11 signature + size + SHA-256 over the downloaded bytes
//   3. device preconditions, cheapest-to-explain last so the earlier, more
//      security-relevant refusals always win when several apply.
//
// Android 11 (API 30) is the floor the queue row names. Below that the
// scoped-storage and package-installer behaviour this flow assumes does not
// hold, so the sideload is refused rather than attempted.
#pragma once

#include "poko/publishing/installer_verify.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

// Android 11. The queue row's acceptance is "Installs on Android 11".
inline constexpr int kMinSideloadSdk = 30;

// Android stages the APK before it swaps it in, so the device needs room for
// the download plus the installer's own copy.
inline constexpr std::uint64_t kSideloadStorageFactor = 2;

struct ApkDescriptor {
  InstallerDescriptor installer;  // VER-11 descriptor; platform must be "android"
  std::string package_name;       // e.g. "com.poko.client"
  std::uint64_t version_code{0};  // strictly increasing per release
  int min_sdk{0};                 // manifest minSdkVersion
  std::string signer_sha256;      // signing certificate digest, 64 lowercase hex
  std::vector<std::string> abis;  // native ABIs the APK carries
};

struct DeviceState {
  int sdk_int{0};
  std::string abi;                       // the device's primary ABI
  bool install_unknown_apps_allowed{false};
  bool installed{false};                 // is a PokoX build already present
  std::string installed_package;
  std::uint64_t installed_version_code{0};
  std::string installed_signer_sha256;   // 64 lowercase hex when installed
  std::uint64_t free_bytes{0};
};

enum class SideloadError : std::uint8_t {
  none,
  malformed_apk_descriptor,
  not_android_artifact,
  verification_failed,
  sdk_too_old,
  abi_unsupported,
  unknown_sources_blocked,
  package_mismatch,
  signer_mismatch,
  downgrade_blocked,
  insufficient_storage,
};

[[nodiscard]] inline const char* sideload_error_name(SideloadError error) {
  switch (error) {
    case SideloadError::none: return "none";
    case SideloadError::malformed_apk_descriptor: return "malformed_apk_descriptor";
    case SideloadError::not_android_artifact: return "not_android_artifact";
    case SideloadError::verification_failed: return "verification_failed";
    case SideloadError::sdk_too_old: return "sdk_too_old";
    case SideloadError::abi_unsupported: return "abi_unsupported";
    case SideloadError::unknown_sources_blocked: return "unknown_sources_blocked";
    case SideloadError::package_mismatch: return "package_mismatch";
    case SideloadError::signer_mismatch: return "signer_mismatch";
    case SideloadError::downgrade_blocked: return "downgrade_blocked";
    case SideloadError::insufficient_storage: return "insufficient_storage";
  }
  return "unknown";
}

// What the client should tell the user. Only the two recoverable states get a
// call to action; everything else is a refusal the user cannot fix.
[[nodiscard]] inline const char* sideload_user_message(SideloadError error) {
  switch (error) {
    case SideloadError::none:
      return "Ready to install.";
    case SideloadError::unknown_sources_blocked:
      return "Allow PokoX to install unknown apps, then try again.";
    case SideloadError::insufficient_storage:
      return "Free up space on this device, then try again.";
    case SideloadError::sdk_too_old:
      return "PokoX needs Android 11 or newer.";
    case SideloadError::abi_unsupported:
      return "This build does not support this device's processor.";
    case SideloadError::downgrade_blocked:
      return "A newer PokoX build is already installed.";
    default:
      return "This download could not be verified. PokoX kept your current build.";
  }
}

struct SideloadPlan {
  SideloadError error{SideloadError::none};
  bool update{false};              // replacing an existing install
  std::uint64_t required_bytes{0}; // download plus the installer's staged copy
  std::uint64_t version_code{0};
  std::string package_name;
  std::string session_label;       // what the install session is named
};

[[nodiscard]] inline bool well_formed(const ApkDescriptor& d) {
  return well_formed(d.installer) && d.installer.platform == "android" &&
         installer_detail::single_line(d.package_name) &&
         d.package_name.find(' ') == std::string::npos &&
         d.package_name.find('.') != std::string::npos && d.version_code > 0 &&
         d.min_sdk > 0 && installer_detail::lower_hex(d.signer_sha256, 64) &&
         !d.abis.empty();
}

[[nodiscard]] inline bool abi_supported(const ApkDescriptor& d, std::string_view device_abi) {
  for (const std::string& abi : d.abis) {
    if (abi == device_abi) return true;
  }
  return false;
}

// The whole decision. `bytes` is the downloaded APK; `verifier` is the same
// injected registry-signature primitive VER-11 uses.
[[nodiscard]] inline SideloadPlan plan_sideload(const ApkDescriptor& descriptor,
                                                const DeviceState& device,
                                                std::span<const std::uint8_t> bytes,
                                                const SignatureVerifier& verifier) {
  SideloadPlan plan;
  plan.package_name = descriptor.package_name;
  plan.version_code = descriptor.version_code;

  if (descriptor.installer.platform != "android") {
    plan.error = SideloadError::not_android_artifact;
    return plan;
  }
  if (!well_formed(descriptor)) {
    plan.error = SideloadError::malformed_apk_descriptor;
    return plan;
  }
  if (verify_installer(descriptor.installer, bytes, verifier) != InstallerVerifyError::none) {
    plan.error = SideloadError::verification_failed;
    return plan;
  }
  if (device.sdk_int < kMinSideloadSdk || device.sdk_int < descriptor.min_sdk) {
    plan.error = SideloadError::sdk_too_old;
    return plan;
  }
  if (!abi_supported(descriptor, device.abi)) {
    plan.error = SideloadError::abi_unsupported;
    return plan;
  }
  if (!device.install_unknown_apps_allowed) {
    plan.error = SideloadError::unknown_sources_blocked;
    return plan;
  }

  if (device.installed) {
    if (device.installed_package != descriptor.package_name) {
      plan.error = SideloadError::package_mismatch;
      return plan;
    }
    // Android refuses an update signed by a different certificate. Catching it
    // here keeps the user's existing build instead of a dead install session.
    if (device.installed_signer_sha256 != descriptor.signer_sha256) {
      plan.error = SideloadError::signer_mismatch;
      return plan;
    }
    if (descriptor.version_code <= device.installed_version_code) {
      plan.error = SideloadError::downgrade_blocked;
      return plan;
    }
    plan.update = true;
  }

  plan.required_bytes = descriptor.installer.size * kSideloadStorageFactor;
  if (device.free_bytes < plan.required_bytes) {
    plan.error = SideloadError::insufficient_storage;
    return plan;
  }

  plan.session_label = descriptor.package_name + "@" + descriptor.installer.word + "+" +
                       std::to_string(descriptor.installer.position) + "." +
                       std::to_string(descriptor.version_code);
  return plan;
}

[[nodiscard]] inline bool should_sideload(const SideloadPlan& plan) {
  return plan.error == SideloadError::none && !plan.session_label.empty();
}

}  // namespace poko::publishing
