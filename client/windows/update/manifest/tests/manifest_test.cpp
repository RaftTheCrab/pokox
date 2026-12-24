// CLI-01: signed update manifest and boot fallback. A test key signs canonical
// manifest text; the cases cover a valid staged update (including numeric
// version ordering and CRLF input) and every fallback: corrupted payload byte,
// wrong signer, tampered field, missing/oversized/malformed manifest, unsafe
// payload path, claimed size mismatch, missing payload, unsigned manifest and
// an anchor mismatch. Each fallback must keep the current version.
#include "poko/update/manifest.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::update::BootChoice;
using poko::update::BootPlan;
using poko::update::ManifestError;
using poko::update::TrustAnchor;
using poko::update::plan_boot;

std::string to_hex(const std::uint8_t* bytes, std::size_t size) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(size * 2);
  for (std::size_t i = 0; i < size; ++i) {
    out.push_back(kDigits[bytes[i] >> 4]);
    out.push_back(kDigits[bytes[i] & 0x0F]);
  }
  return out;
}

bool sha256(std::string_view data, std::array<std::uint8_t, 32>& digest) {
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

std::string sha256_hex(std::string_view data) {
  std::array<std::uint8_t, 32> digest{};
  if (!sha256(data, digest)) return {};
  return to_hex(digest.data(), digest.size());
}

struct TestKey {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_KEY_HANDLE key = nullptr;
  TrustAnchor anchor{};

  TestKey() {
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) {
      return;
    }
    if (BCryptGenerateKeyPair(algorithm, &key, 256, 0) != 0) return;
    if (BCryptFinalizeKeyPair(key, 0) != 0) return;

    ULONG size = 0;
    BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, nullptr, 0, &size, 0);
    std::vector<std::uint8_t> blob(size);
    if (BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, blob.data(), size, &size, 0) != 0) {
      return;
    }
    if (size >= sizeof(BCRYPT_ECCKEY_BLOB) + 64) {
      std::memcpy(anchor.xy.data(), blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), 64);
    }
  }

  ~TestKey() {
    if (key != nullptr) BCryptDestroyKey(key);
    if (algorithm != nullptr) BCryptCloseAlgorithmProvider(algorithm, 0);
  }

  TestKey(const TestKey&) = delete;
  TestKey& operator=(const TestKey&) = delete;

  std::array<std::uint8_t, 64> sign(std::string_view text) const {
    std::array<std::uint8_t, 64> signature{};
    std::array<std::uint8_t, 32> digest{};
    if (!sha256(text, digest)) return signature;
    ULONG size = static_cast<ULONG>(signature.size());
    BCryptSignHash(key, nullptr, digest.data(), static_cast<ULONG>(digest.size()),
                   signature.data(), size, &size, 0);
    return signature;
  }
};

std::string manifest_raw(TestKey& key, std::string_view version, std::string_view payload,
                         std::uint64_t size, std::string_view sha256_value) {
  std::string text = "poko-update 1\nversion ";
  text.append(version);
  text.append("\npayload ");
  text.append(payload);
  text.append("\nsize ");
  text.append(std::to_string(size));
  text.append("\nsha256 ");
  text.append(sha256_value);
  text.push_back('\n');

  const auto signature = key.sign(text);
  text.append("sig ");
  text.append(to_hex(signature.data(), signature.size()));
  text.push_back('\n');
  return text;
}

std::string manifest_for(TestKey& key, std::string_view version, std::string_view payload_rel,
                         std::string_view payload,
                         std::optional<std::uint64_t> claimed_size = std::nullopt) {
  return manifest_raw(key, version, payload_rel,
                      claimed_size.value_or(static_cast<std::uint64_t>(payload.size())),
                      sha256_hex(payload));
}

void write_file(const std::filesystem::path& path, std::string_view bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

struct TempRoot {
  std::filesystem::path path;

  TempRoot() {
    path = std::filesystem::temp_directory_path() /
           ("poko-update-test-" + std::to_string(GetCurrentProcessId()) + "-" +
            std::to_string(reinterpret_cast<std::uintptr_t>(&failures)));
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path);
  }

  ~TempRoot() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }

  std::filesystem::path fresh(std::string_view name) const {
    const std::filesystem::path dir = path / name;
    std::filesystem::create_directories(dir);
    return dir;
  }
};

BootPlan run_case(const std::filesystem::path& dir, const TrustAnchor& anchor,
                  std::string_view current, std::string_view manifest,
                  std::string_view payload = "game payload bytes") {
  write_file(dir / "manifest.txt", manifest);
  write_file(dir / "bin" / "game.pmes", payload);
  return plan_boot(dir, anchor, current);
}

}  // namespace

int main() {
  TempRoot temp;
  TestKey key;
  CHECK(!key.anchor.empty());

  const std::string payload = "game payload bytes";
  const std::string_view payload_rel = "bin/game.pmes";

  {
    const auto dir = temp.fresh("valid");
    const BootPlan plan =
        run_case(dir, key.anchor, "1.9.0", manifest_for(key, "1.10.0", payload_rel, payload));
    CHECK(plan.choice == BootChoice::staged);
    CHECK(plan.reason == ManifestError::none);
    CHECK(plan.version == "1.10.0");
    CHECK(plan.payload == dir / payload_rel);
  }

  {
    const auto dir = temp.fresh("crlf");
    std::string text = manifest_for(key, "2.0.0", payload_rel, payload);
    std::string crlf;
    for (const char c : text) {
      if (c == '\n') crlf.push_back('\r');
      crlf.push_back(c);
    }
    const BootPlan plan = run_case(dir, key.anchor, "1.9.0", crlf);
    CHECK(plan.choice == BootChoice::staged);
    CHECK(plan.version == "2.0.0");
  }

  {
    const auto dir = temp.fresh("corrupt-payload");
    std::string corrupt = payload;
    corrupt[0] = static_cast<char>(corrupt[0] ^ 0x01);
    const BootPlan plan =
        run_case(dir, key.anchor, "1.9.0", manifest_for(key, "1.10.0", payload_rel, payload),
                 corrupt);
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::payload_hash_mismatch);
    CHECK(plan.version == "1.9.0");
  }

  {
    const auto dir = temp.fresh("wrong-signer");
    TestKey other;
    const BootPlan plan =
        run_case(dir, key.anchor, "1.9.0", manifest_for(other, "1.10.0", payload_rel, payload));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::bad_signature);
  }

  {
    const auto dir = temp.fresh("tampered");
    std::string text = manifest_for(key, "1.10.0", payload_rel, payload);
    const std::size_t at = text.find("version 1.10.0");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, 14, "version 1.11.0");
    const BootPlan plan = run_case(dir, key.anchor, "1.9.0", text);
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::bad_signature);
  }

  {
    const auto dir = temp.fresh("unsigned");
    std::string text = manifest_for(key, "1.10.0", payload_rel, payload);
    const std::size_t at = text.find("sig ");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, std::string::npos, std::string("sig ") + std::string(128, '0') + "\n");
    const BootPlan plan = run_case(dir, key.anchor, "1.9.0", text);
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::bad_signature);
  }

  {
    const auto dir = temp.fresh("missing-manifest");
    write_file(dir / "bin" / "game.pmes", payload);
    const BootPlan plan = plan_boot(dir, key.anchor, "1.9.0");
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::unreadable);
  }

  {
    const auto dir = temp.fresh("malformed");
    const BootPlan plan = run_case(dir, key.anchor, "1.9.0", "poko-update 1\n");
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::malformed);
  }

  {
    const auto dir = temp.fresh("unsafe-path");
    const BootPlan plan =
        run_case(dir, key.anchor, "1.9.0", manifest_for(key, "1.10.0", "../evil", payload));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::unsafe_payload_path);
  }

  {
    const auto dir = temp.fresh("size-mismatch");
    const BootPlan plan = run_case(
        dir, key.anchor, "1.9.0",
        manifest_for(key, "1.10.0", payload_rel, payload, payload.size() + 1));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::payload_size_mismatch);
  }

  {
    const auto dir = temp.fresh("missing-payload");
    write_file(dir / "manifest.txt", manifest_for(key, "1.10.0", payload_rel, payload));
    const BootPlan plan = plan_boot(dir, key.anchor, "1.9.0");
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::payload_missing);
  }

  {
    const auto dir = temp.fresh("not-newer");
    const BootPlan plan =
        run_case(dir, key.anchor, "1.10.0", manifest_for(key, "1.10.0", payload_rel, payload));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::not_newer);
  }

  {
    const auto dir = temp.fresh("older");
    const BootPlan plan =
        run_case(dir, key.anchor, "1.10.0", manifest_for(key, "1.9.9", payload_rel, payload));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::not_newer);
  }

  {
    const auto dir = temp.fresh("too-large");
    const std::string huge(70 * 1024, 'a');
    write_file(dir / "manifest.txt", huge);
    const BootPlan plan = plan_boot(dir, key.anchor, "1.9.0");
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::too_large);
  }

  {
    const auto dir = temp.fresh("bad-hash");
    BootPlan plan = run_case(
        dir, key.anchor, "1.9.0",
        manifest_raw(key, "1.10.0", payload_rel, payload.size(), std::string(64, 'A')));
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::invalid_hash);

    plan = run_case(dir, key.anchor, "1.9.0",
                    manifest_raw(key, "1.10.0", payload_rel, payload.size(), sha256_hex(payload) + "00"));
    CHECK(plan.reason == ManifestError::invalid_hash);
  }

  {
    const auto dir = temp.fresh("empty-anchor");
    const std::string text = manifest_for(key, "1.10.0", payload_rel, payload);
    const BootPlan plan = run_case(dir, TrustAnchor{}, "1.9.0", text);
    CHECK(plan.choice == BootChoice::current);
    CHECK(plan.reason == ManifestError::bad_signature);
  }

  CHECK(std::string_view(poko::update::manifest_error_name(ManifestError::bad_signature)) ==
        "bad_signature");
  CHECK(std::string_view(poko::update::manifest_error_name(ManifestError::payload_hash_mismatch)) ==
        "payload_hash_mismatch");

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("all signed update manifest checks passed");
  return 0;
}
