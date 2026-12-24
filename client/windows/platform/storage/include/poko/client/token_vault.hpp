#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace poko::client {

// CLI-02: refresh tokens live in the Windows Credential Manager
// (CRED_TYPE_GENERIC, DPAPI-backed), never in a plaintext file. The vault is
// user-scoped by the credential store; `save` overwrites the same target and
// `erase` is idempotent. Token bytes are stored as an opaque blob, so a token
// is returned exactly as written (no C-string truncation at a NUL byte).
//
// The Android client uses Android Keystore for the same row; this is the
// Windows side. A target outside the default is for tests and per-profile
// isolation.

enum class VaultError {
  none,
  invalid_token,
  too_large,
  not_found,
  access_denied,
  platform_error,
};

struct VaultStatus {
  VaultError error = VaultError::none;
  unsigned long win32_code = 0;

  [[nodiscard]] bool ok() const { return error == VaultError::none; }
};

struct TokenLoad {
  std::optional<std::string> token;
  VaultStatus status;
};

class TokenVault {
 public:
  explicit TokenVault(std::wstring target = L"PokoX/refresh-token");

  [[nodiscard]] const std::wstring& target() const { return target_; }

  // Stores `token` under this vault's target. Empty tokens and blobs larger
  // than the Credential Manager limit are rejected without touching the
  // stored value.
  [[nodiscard]] VaultStatus save(std::string_view token);

  // Reads the stored token; `not_found` means no token was ever saved or it
  // was erased.
  [[nodiscard]] TokenLoad load() const;

  // Removes the stored token. Erasing an absent token succeeds.
  [[nodiscard]] VaultStatus erase() const;

 private:
  std::wstring target_;
};

}  // namespace poko::client
