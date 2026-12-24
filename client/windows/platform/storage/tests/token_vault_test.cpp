// CLI-02: refresh-token storage in the Windows Credential Manager. Asserts a
// round trip, overwrite, target isolation, binary fidelity, empty/oversized
// rejection without clobbering the stored value, and idempotent erase. The
// test credential is removed on every exit path; no file holds the token.
#include "poko/client/token_vault.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincred.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::client::TokenVault;
using poko::client::VaultError;

struct EraseOnExit {
  const TokenVault& vault;
  ~EraseOnExit() { (void)vault.erase(); }
};

}  // namespace

int main() {
  const std::wstring target = L"PokoX/test/" + std::to_wstring(GetCurrentProcessId()) + L"/" +
                              std::to_wstring(reinterpret_cast<std::uintptr_t>(&failures));
  TokenVault vault(target);
  EraseOnExit cleanup{vault};
  (void)vault.erase();

  const auto missing = vault.load();
  CHECK(!missing.token.has_value());
  CHECK(missing.status.error == VaultError::not_found);

  CHECK(vault.save("").error == VaultError::invalid_token);
  CHECK(vault.load().status.error == VaultError::not_found);

  const std::string first = "test-refresh-token-1";
  CHECK(vault.save(first).ok());
  auto loaded = vault.load();
  CHECK(loaded.status.ok());
  CHECK(loaded.token.has_value());
  if (loaded.token.has_value()) CHECK(*loaded.token == first);

  const std::string second = "test-refresh-token-2-longer";
  CHECK(vault.save(second).ok());
  loaded = vault.load();
  CHECK(loaded.token.has_value());
  if (loaded.token.has_value()) CHECK(*loaded.token == second);

  TokenVault other(target + L"/other");
  CHECK(!other.load().token.has_value());
  CHECK(other.load().status.error == VaultError::not_found);
  CHECK(other.erase().ok());

  std::string binary = std::string("tok\0en", 6);
  binary.push_back(static_cast<char>(0xFF));
  CHECK(vault.save(binary).ok());
  loaded = vault.load();
  CHECK(loaded.token.has_value());
  if (loaded.token.has_value()) {
    CHECK(*loaded.token == binary);
    CHECK(loaded.token->size() == binary.size());
  }

  const std::string max_token(CRED_MAX_CREDENTIAL_BLOB_SIZE, 'x');
  CHECK(vault.save(max_token).ok());
  loaded = vault.load();
  CHECK(loaded.token.has_value());
  if (loaded.token.has_value()) CHECK(*loaded.token == max_token);

  const std::string oversized(CRED_MAX_CREDENTIAL_BLOB_SIZE + 1, 'x');
  CHECK(vault.save(oversized).error == VaultError::too_large);
  loaded = vault.load();
  CHECK(loaded.status.ok());
  CHECK(loaded.token.has_value());
  if (loaded.token.has_value()) CHECK(*loaded.token == max_token);

  CHECK(vault.erase().ok());
  CHECK(vault.load().status.error == VaultError::not_found);
  CHECK(!vault.load().token.has_value());
  CHECK(vault.erase().ok());

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("all token vault checks passed");
  return 0;
}
