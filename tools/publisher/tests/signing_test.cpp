// PUB-01: developer key generation and manifest signing. Generates an ECDSA
// P-256 key, round-trips it through a key file, signs a manifest the CLI-01
// parser accepts, and proves the result verifies and boots as staged. Also
// asserts tampered text, a different signer, a corrupted staged payload and
// invalid fields are rejected.
#include "poko/publish/signing.hpp"
#include "poko/update/manifest.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::publish::DeveloperKey;
using poko::publish::generate_key;
using poko::publish::load_key;
using poko::publish::public_key_hex;
using poko::publish::save_key;
using poko::publish::sign_manifest;
using poko::update::BootChoice;
using poko::update::ManifestError;
using poko::update::TrustAnchor;

void write_file(const std::filesystem::path& path, std::string_view bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

struct TempRoot {
  std::filesystem::path path;

  TempRoot() {
    path = std::filesystem::temp_directory_path() /
           ("poko-publish-test-" + std::to_string(GetCurrentProcessId()) + "-" +
            std::to_string(reinterpret_cast<std::uintptr_t>(&failures)));
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path);
  }

  ~TempRoot() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

}  // namespace

int main() {
  TempRoot temp;
  const std::string payload = "publisher payload bytes";
  const std::filesystem::path payload_path = temp.path / "payload.bin";
  write_file(payload_path, payload);

  DeveloperKey key;
  CHECK(generate_key(key));
  CHECK(key.private_blob.size() > sizeof(BCRYPT_ECCKEY_BLOB));
  CHECK(public_key_hex(key).size() == 128);

  const std::filesystem::path key_path = temp.path / "developer.key";
  CHECK(save_key(key_path, key));
  const std::optional<DeveloperKey> loaded = load_key(key_path);
  CHECK(loaded.has_value());
  if (!loaded.has_value()) return 1;
  CHECK(loaded->public_xy == key.public_xy);
  CHECK(loaded->private_blob == key.private_blob);

  const std::optional<std::string> text =
      sign_manifest(*loaded, "2.1.0", "bin/payload.bin", payload_path);
  CHECK(text.has_value());
  if (!text.has_value()) return 1;

  const auto parsed = poko::update::parse_manifest(*text);
  CHECK(parsed.ok());
  if (!parsed.ok()) return 1;
  CHECK(parsed.manifest->version == "2.1.0");
  CHECK(parsed.manifest->payload == "bin/payload.bin");
  CHECK(parsed.manifest->size == payload.size());
  CHECK(parsed.manifest->sha256 == poko::update::file_sha256_hex(payload_path));
  CHECK(parsed.manifest->signed_text == poko::update::manifest_signed_text(
                                            "2.1.0", "bin/payload.bin", payload.size(),
                                            parsed.manifest->sha256));

  TrustAnchor anchor;
  anchor.xy = loaded->public_xy;
  CHECK(poko::update::verify_signature(*parsed.manifest, anchor));

  const std::filesystem::path stage = temp.path / "stage";
  write_file(stage / "manifest.txt", *text);
  write_file(stage / "bin" / "payload.bin", payload);
  const auto plan = poko::update::plan_boot(stage, anchor, "2.0.0");
  CHECK(plan.choice == BootChoice::staged);
  CHECK(plan.reason == ManifestError::none);
  CHECK(plan.version == "2.1.0");

  std::string tampered = *text;
  const std::size_t at = tampered.find("version 2.1.0");
  CHECK(at != std::string::npos);
  if (at != std::string::npos) tampered.replace(at, 13, "version 2.2.0");
  const auto tampered_parsed = poko::update::parse_manifest(tampered);
  CHECK(tampered_parsed.ok());
  if (tampered_parsed.ok()) {
    CHECK(!poko::update::verify_signature(*tampered_parsed.manifest, anchor));
  }

  DeveloperKey other;
  CHECK(generate_key(other));
  CHECK(public_key_hex(other) != public_key_hex(key));
  const auto other_text = sign_manifest(other, "2.1.0", "bin/payload.bin", payload_path);
  CHECK(other_text.has_value());
  if (other_text.has_value()) {
    const auto other_parsed = poko::update::parse_manifest(*other_text);
    CHECK(other_parsed.ok());
    if (other_parsed.ok()) {
      CHECK(!poko::update::verify_signature(*other_parsed.manifest, anchor));
      CHECK(poko::update::verify_signature(*other_parsed.manifest,
                                           TrustAnchor{.xy = other.public_xy}));
    }
  }

  std::string corrupt = payload;
  corrupt[0] = static_cast<char>(corrupt[0] ^ 0x01);
  write_file(stage / "bin" / "payload.bin", corrupt);
  const auto corrupt_plan = poko::update::plan_boot(stage, anchor, "2.0.0");
  CHECK(corrupt_plan.choice == BootChoice::current);
  CHECK(corrupt_plan.reason == ManifestError::payload_hash_mismatch);

  CHECK(!sign_manifest(*loaded, "2..1", "bin/payload.bin", payload_path).has_value());
  CHECK(!sign_manifest(*loaded, "2.1.0", "../evil", payload_path).has_value());
  CHECK(!sign_manifest(*loaded, "2.1.0", "bin/payload.bin", temp.path / "missing.bin")
             .has_value());

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("all publisher signing checks passed");
  return 0;
}
