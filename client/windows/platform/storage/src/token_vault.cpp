#include "poko/client/token_vault.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincred.h>

#include <utility>

namespace poko::client {
namespace {

[[nodiscard]] VaultStatus status_from_win32(unsigned long code) {
  if (code == ERROR_NOT_FOUND) return {VaultError::not_found, code};
  if (code == ERROR_ACCESS_DENIED || code == ERROR_NO_SUCH_LOGON_SESSION ||
      code == ERROR_PRIVILEGE_NOT_HELD) {
    return {VaultError::access_denied, code};
  }
  return {VaultError::platform_error, code};
}

}  // namespace

TokenVault::TokenVault(std::wstring target) : target_(std::move(target)) {}

VaultStatus TokenVault::save(std::string_view token) {
  if (token.empty()) return {VaultError::invalid_token, ERROR_INVALID_DATA};
  if (token.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) {
    return {VaultError::too_large, static_cast<unsigned long>(ERROR_INVALID_PARAMETER)};
  }

  CREDENTIALW credential{};
  credential.Type = CRED_TYPE_GENERIC;
  credential.TargetName = const_cast<LPWSTR>(target_.c_str());
  credential.Comment = const_cast<LPWSTR>(L"PokoX refresh token");
  credential.CredentialBlobSize = static_cast<DWORD>(token.size());
  credential.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(token.data()));
  credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
  credential.UserName = const_cast<LPWSTR>(L"poko");

  if (CredWriteW(&credential, 0) == FALSE) return status_from_win32(GetLastError());
  return {};
}

TokenLoad TokenVault::load() const {
  PCREDENTIALW credential = nullptr;
  if (CredReadW(target_.c_str(), CRED_TYPE_GENERIC, 0, &credential) == FALSE) {
    return {std::nullopt, status_from_win32(GetLastError())};
  }

  TokenLoad out;
  out.token = std::string(reinterpret_cast<const char*>(credential->CredentialBlob),
                          credential->CredentialBlobSize);
  CredFree(credential);
  return out;
}

VaultStatus TokenVault::erase() const {
  if (CredDeleteW(target_.c_str(), CRED_TYPE_GENERIC, 0) == FALSE) {
    const unsigned long code = GetLastError();
    if (code != ERROR_NOT_FOUND) return status_from_win32(code);
  }
  return {};
}

}  // namespace poko::client
