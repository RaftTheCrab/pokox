#include "poko/publish/signing.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <cstring>
#include <fstream>
#include <vector>

namespace poko::publish {
namespace {

constexpr std::size_t kMaxKeyFileBytes = 4096;

[[nodiscard]] std::string to_hex(const std::uint8_t* bytes, std::size_t size) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(size * 2);
  for (std::size_t i = 0; i < size; ++i) {
    out.push_back(kDigits[bytes[i] >> 4]);
    out.push_back(kDigits[bytes[i] & 0x0F]);
  }
  return out;
}

[[nodiscard]] bool sha256(std::string_view data, std::array<std::uint8_t, 32>& digest) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
    return false;
  }
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;
  if (ok) {
    ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                        static_cast<ULONG>(data.size()), 0) == 0;
  }
  if (ok) ok = BCryptFinishHash(hash, digest.data(), 32, 0) == 0;
  if (hash != nullptr) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

[[nodiscard]] bool derive_public(const std::vector<std::uint8_t>& private_blob,
                                 std::array<std::uint8_t, 64>& public_xy) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) {
    return false;
  }
  BCRYPT_KEY_HANDLE key = nullptr;
  bool ok = BCryptImportKeyPair(algorithm, nullptr, BCRYPT_ECCPRIVATE_BLOB, &key,
                                const_cast<PUCHAR>(private_blob.data()),
                                static_cast<ULONG>(private_blob.size()), 0) == 0;
  if (ok) {
    ULONG size = 0;
    BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, nullptr, 0, &size, 0);
    std::vector<std::uint8_t> blob(size);
    ok = size >= sizeof(BCRYPT_ECCKEY_BLOB) + 64 &&
         BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, blob.data(), size, &size, 0) == 0;
    if (ok) std::memcpy(public_xy.data(), blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), 64);
  }
  if (key != nullptr) BCryptDestroyKey(key);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

[[nodiscard]] std::optional<std::string> sign_text(const DeveloperKey& key,
                                                   std::string_view text) {
  if (key.private_blob.empty()) return std::nullopt;

  std::array<std::uint8_t, 32> digest{};
  if (!sha256(text, digest)) return std::nullopt;

  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) {
    return std::nullopt;
  }
  BCRYPT_KEY_HANDLE handle = nullptr;
  bool ok = BCryptImportKeyPair(algorithm, nullptr, BCRYPT_ECCPRIVATE_BLOB, &handle,
                                const_cast<PUCHAR>(key.private_blob.data()),
                                static_cast<ULONG>(key.private_blob.size()), 0) == 0;
  std::array<std::uint8_t, 64> signature{};
  if (ok) {
    ULONG size = static_cast<ULONG>(signature.size());
    ok = BCryptSignHash(handle, nullptr, digest.data(), static_cast<ULONG>(digest.size()),
                        signature.data(), size, &size, 0) == 0;
  }
  if (handle != nullptr) BCryptDestroyKey(handle);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  if (!ok) return std::nullopt;
  return to_hex(signature.data(), signature.size());
}

}  // namespace

bool generate_key(DeveloperKey& key) {
  key = {};
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) {
    return false;
  }
  BCRYPT_KEY_HANDLE handle = nullptr;
  bool ok = BCryptGenerateKeyPair(algorithm, &handle, 256, 0) == 0 &&
            BCryptFinalizeKeyPair(handle, 0) == 0;
  if (ok) {
    ULONG size = 0;
    BCryptExportKey(handle, nullptr, BCRYPT_ECCPRIVATE_BLOB, nullptr, 0, &size, 0);
    key.private_blob.resize(size);
    ok = size > sizeof(BCRYPT_ECCKEY_BLOB) &&
         BCryptExportKey(handle, nullptr, BCRYPT_ECCPRIVATE_BLOB, key.private_blob.data(), size,
                         &size, 0) == 0;
    if (ok) key.private_blob.resize(size);
  }
  if (handle != nullptr) BCryptDestroyKey(handle);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  if (ok) ok = derive_public(key.private_blob, key.public_xy);
  if (!ok) key = {};
  return ok;
}

bool save_key(const std::filesystem::path& path, const DeveloperKey& key) {
  if (key.private_blob.empty()) return false;
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(reinterpret_cast<const char*>(key.private_blob.data()),
            static_cast<std::streamsize>(key.private_blob.size()));
  return out.good();
}

std::optional<DeveloperKey> load_key(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size <= 0 || size > static_cast<std::streamoff>(kMaxKeyFileBytes)) return std::nullopt;
  in.seekg(0, std::ios::beg);

  DeveloperKey key;
  key.private_blob.resize(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(key.private_blob.data()), size);
  if (!in) return std::nullopt;
  if (!derive_public(key.private_blob, key.public_xy)) return std::nullopt;
  return key;
}

std::string public_key_hex(const DeveloperKey& key) {
  return to_hex(key.public_xy.data(), key.public_xy.size());
}

std::optional<std::string> sign_manifest(const DeveloperKey& key, std::string_view version,
                                         std::string_view payload_relative,
                                         const std::filesystem::path& payload_file) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(payload_file, error);
  if (error) return std::nullopt;

  const std::string sha256 = poko::update::file_sha256_hex(payload_file);
  if (sha256.empty()) return std::nullopt;

  const std::string signed_text = poko::update::manifest_signed_text(
      version, payload_relative, static_cast<std::uint64_t>(size), sha256);

  const std::string probe = signed_text + "sig " + std::string(128, '0') + "\n";
  if (!poko::update::parse_manifest(probe).ok()) return std::nullopt;

  const std::optional<std::string> signature = sign_text(key, signed_text);
  if (!signature.has_value()) return std::nullopt;
  return signed_text + "sig " + *signature + "\n";
}

}  // namespace poko::publish
