#include "poko/update/manifest.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <vector>

namespace poko::update {
namespace {

constexpr std::size_t kMaxManifestBytes = 64 * 1024;
constexpr std::uint64_t kMaxPayloadBytes = std::uint64_t{1} << 33;

[[nodiscard]] bool is_lower_hex(std::string_view text, std::size_t expected) {
  if (text.size() != expected) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

[[nodiscard]] std::vector<std::uint8_t> decode_hex(std::string_view text) {
  const auto nibble = [](char c) -> std::uint8_t {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    return static_cast<std::uint8_t>(c - 'a' + 10);
  };
  std::vector<std::uint8_t> out;
  out.reserve(text.size() / 2);
  for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
    out.push_back(static_cast<std::uint8_t>((nibble(text[i]) << 4) | nibble(text[i + 1])));
  }
  return out;
}

[[nodiscard]] std::string to_lower_hex(const std::array<std::uint8_t, 32>& digest) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (const std::uint8_t byte : digest) {
    out.push_back(kDigits[byte >> 4]);
    out.push_back(kDigits[byte & 0x0F]);
  }
  return out;
}

[[nodiscard]] ManifestError read_manifest_file(const std::filesystem::path& path,
                                               std::string& text) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return ManifestError::unreadable;

  text.clear();
  text.reserve(4096);
  char buffer[4096];
  while (in) {
    in.read(buffer, sizeof buffer);
    const auto read = in.gcount();
    if (read > 0) {
      if (text.size() + static_cast<std::size_t>(read) > kMaxManifestBytes) {
        return ManifestError::too_large;
      }
      text.append(buffer, static_cast<std::size_t>(read));
    }
  }
  if (in.bad()) return ManifestError::unreadable;
  return ManifestError::none;
}

[[nodiscard]] bool split_lines(std::string_view text, std::vector<std::string>& lines) {
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t newline = text.find('\n', start);
    std::string_view line =
        newline == std::string_view::npos ? text.substr(start) : text.substr(start, newline - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.find('\r') != std::string_view::npos ||
        line.find('\0') != std::string_view::npos) {
      return false;
    }
    lines.emplace_back(line);
    if (newline == std::string_view::npos) break;
    start = newline + 1;
  }
  return !lines.empty();
}

[[nodiscard]] bool valid_version(std::string_view version) {
  if (version.empty() || version.size() > 40) return false;
  int components = 1;
  std::size_t start = 0;
  while (true) {
    const std::size_t dot = version.find('.', start);
    const std::string_view part =
        dot == std::string_view::npos ? version.substr(start) : version.substr(start, dot - start);
    if (part.empty() || part.size() > 9) return false;
    for (const char c : part) {
      if (c < '0' || c > '9') return false;
    }
    if (dot == std::string_view::npos) break;
    ++components;
    start = dot + 1;
    if (components > 4) return false;
  }
  return true;
}

[[nodiscard]] bool valid_size(std::string_view text, std::uint64_t& size) {
  if (text.empty() || text.size() > 10) return false;
  std::uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<std::uint64_t>(c - '0');
    if (value > kMaxPayloadBytes) return false;
  }
  if (value == 0) return false;
  size = value;
  return true;
}

[[nodiscard]] bool safe_payload_path(std::string_view path) {
  if (path.empty() || path.size() > 512) return false;
  if (path.front() == '/' || path.front() == '\\') return false;
  if (path.size() >= 2 && path[1] == ':') return false;
  std::size_t start = 0;
  while (true) {
    std::size_t slash = path.find_first_of("/\\", start);
    const std::string_view part =
        slash == std::string_view::npos ? path.substr(start) : path.substr(start, slash - start);
    if (part.empty() || part == "." || part == "..") return false;
    if (slash == std::string_view::npos) break;
    start = slash + 1;
  }
  return true;
}

[[nodiscard]] std::vector<std::uint64_t> version_parts(std::string_view version) {
  std::vector<std::uint64_t> parts;
  std::size_t start = 0;
  while (true) {
    const std::size_t dot = version.find('.', start);
    const std::string_view part =
        dot == std::string_view::npos ? version.substr(start) : version.substr(start, dot - start);
    std::uint64_t value = 0;
    for (const char c : part) value = value * 10 + static_cast<std::uint64_t>(c - '0');
    parts.push_back(value);
    if (dot == std::string_view::npos) break;
    start = dot + 1;
  }
  return parts;
}

[[nodiscard]] int compare_versions(std::string_view left, std::string_view right) {
  std::vector<std::uint64_t> a = version_parts(left);
  std::vector<std::uint64_t> b = version_parts(right);
  a.resize(4, 0);
  b.resize(4, 0);
  for (std::size_t i = 0; i < 4; ++i) {
    if (a[i] < b[i]) return -1;
    if (a[i] > b[i]) return 1;
  }
  return 0;
}

[[nodiscard]] bool sha256_of(std::string_view data, std::array<std::uint8_t, 32>& digest) {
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

[[nodiscard]] bool sha256_of_file(const std::filesystem::path& path,
                                  std::array<std::uint8_t, 32>& digest) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;

  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
    return false;
  }
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;

  std::vector<char> buffer(64 * 1024);
  while (ok && in) {
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto read = in.gcount();
    if (read > 0) {
      ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()),
                          static_cast<ULONG>(read), 0) == 0;
    }
  }
  if (in.bad()) ok = false;
  if (ok) ok = BCryptFinishHash(hash, digest.data(), 32, 0) == 0;
  if (hash != nullptr) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

}  // namespace

const char* manifest_error_name(ManifestError error) {
  switch (error) {
    case ManifestError::none:
      return "none";
    case ManifestError::unreadable:
      return "unreadable";
    case ManifestError::too_large:
      return "too_large";
    case ManifestError::malformed:
      return "malformed";
    case ManifestError::unsupported_schema:
      return "unsupported_schema";
    case ManifestError::invalid_version:
      return "invalid_version";
    case ManifestError::invalid_size:
      return "invalid_size";
    case ManifestError::invalid_hash:
      return "invalid_hash";
    case ManifestError::invalid_signature:
      return "invalid_signature";
    case ManifestError::unsafe_payload_path:
      return "unsafe_payload_path";
    case ManifestError::bad_signature:
      return "bad_signature";
    case ManifestError::payload_missing:
      return "payload_missing";
    case ManifestError::payload_size_mismatch:
      return "payload_size_mismatch";
    case ManifestError::payload_hash_mismatch:
      return "payload_hash_mismatch";
    case ManifestError::not_newer:
      return "not_newer";
  }
  return "";
}

bool TrustAnchor::empty() const {
  for (const std::uint8_t byte : xy) {
    if (byte != 0) return false;
  }
  return true;
}

ManifestParse parse_manifest(std::string_view text) {
  if (text.size() > kMaxManifestBytes) return {std::nullopt, ManifestError::too_large};

  std::vector<std::string> lines;
  if (!split_lines(text, lines)) return {std::nullopt, ManifestError::malformed};
  if (lines.size() != 6) return {std::nullopt, ManifestError::malformed};
  if (lines[0] != "poko-update 1") return {std::nullopt, ManifestError::unsupported_schema};

  const auto field = [&lines](std::size_t index,
                              std::string_view prefix) -> std::optional<std::string_view> {
    const std::string& line = lines[index];
    if (line.size() <= prefix.size() || !std::string_view(line).starts_with(prefix)) {
      return std::nullopt;
    }
    return std::string_view(line).substr(prefix.size());
  };

  const auto version = field(1, "version ");
  const auto payload = field(2, "payload ");
  const auto size_text = field(3, "size ");
  const auto sha256 = field(4, "sha256 ");
  const auto signature = field(5, "sig ");
  if (!version.has_value() || !payload.has_value() || !size_text.has_value() ||
      !sha256.has_value() || !signature.has_value()) {
    return {std::nullopt, ManifestError::malformed};
  }

  Manifest manifest;
  manifest.version.assign(*version);
  if (!valid_version(manifest.version)) return {std::nullopt, ManifestError::invalid_version};

  manifest.payload.assign(*payload);
  if (!safe_payload_path(manifest.payload)) {
    return {std::nullopt, ManifestError::unsafe_payload_path};
  }

  if (!valid_size(*size_text, manifest.size)) return {std::nullopt, ManifestError::invalid_size};

  manifest.sha256.assign(*sha256);
  if (!is_lower_hex(manifest.sha256, 64)) return {std::nullopt, ManifestError::invalid_hash};

  manifest.signature.assign(*signature);
  if (!is_lower_hex(manifest.signature, 128)) {
    return {std::nullopt, ManifestError::invalid_signature};
  }

  manifest.signed_text.reserve(text.size());
  for (std::size_t i = 0; i < 5; ++i) {
    manifest.signed_text.append(lines[i]);
    manifest.signed_text.push_back('\n');
  }

  return {manifest, ManifestError::none};
}

bool verify_signature(const Manifest& manifest, const TrustAnchor& anchor) {
  if (anchor.empty()) return false;
  if (!is_lower_hex(manifest.signature, 128)) return false;

  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of(manifest.signed_text, digest)) return false;

  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) {
    return false;
  }

  BCRYPT_ECCKEY_BLOB header{};
  header.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
  header.cbKey = 32;
  std::array<std::uint8_t, sizeof(BCRYPT_ECCKEY_BLOB) + 64> blob{};
  std::memcpy(blob.data(), &header, sizeof header);
  std::memcpy(blob.data() + sizeof header, anchor.xy.data(), anchor.xy.size());

  BCRYPT_KEY_HANDLE key = nullptr;
  bool ok = BCryptImportKeyPair(algorithm, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob.data(),
                                static_cast<ULONG>(blob.size()), 0) == 0;
  const std::vector<std::uint8_t> signature = decode_hex(manifest.signature);
  if (ok) {
    ok = BCryptVerifySignature(key, nullptr, digest.data(), static_cast<ULONG>(digest.size()),
                               const_cast<PUCHAR>(signature.data()),
                               static_cast<ULONG>(signature.size()), 0) == 0;
  }
  if (key != nullptr) BCryptDestroyKey(key);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

ManifestError verify_payload(const Manifest& manifest,
                             const std::filesystem::path& payload_path) {
  std::error_code error;
  const std::uint64_t size = std::filesystem::file_size(payload_path, error);
  if (error) return ManifestError::payload_missing;
  if (size != manifest.size) return ManifestError::payload_size_mismatch;

  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of_file(payload_path, digest)) return ManifestError::payload_missing;
  return to_lower_hex(digest) == manifest.sha256 ? ManifestError::none
                                                 : ManifestError::payload_hash_mismatch;
}

std::string manifest_signed_text(std::string_view version, std::string_view payload,
                                 std::uint64_t size, std::string_view sha256) {
  std::string text = "poko-update 1\nversion ";
  text.append(version);
  text.append("\npayload ");
  text.append(payload);
  text.append("\nsize ");
  text.append(std::to_string(size));
  text.append("\nsha256 ");
  text.append(sha256);
  text.push_back('\n');
  return text;
}

std::string file_sha256_hex(const std::filesystem::path& path) {
  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of_file(path, digest)) return {};
  return to_lower_hex(digest);
}

BootPlan plan_boot(const std::filesystem::path& staged_dir, const TrustAnchor& anchor,
                   std::string_view current_version) {
  BootPlan plan;
  plan.version.assign(current_version);

  std::string text;
  const ManifestError read =
      read_manifest_file(staged_dir / "manifest.txt", text);
  if (read != ManifestError::none) {
    plan.reason = read;
    return plan;
  }

  const ManifestParse parsed = parse_manifest(text);
  if (!parsed.ok()) {
    plan.reason = parsed.error;
    return plan;
  }
  const Manifest& manifest = *parsed.manifest;

  if (!verify_signature(manifest, anchor)) {
    plan.reason = ManifestError::bad_signature;
    return plan;
  }

  if (compare_versions(manifest.version, current_version) <= 0) {
    plan.reason = ManifestError::not_newer;
    return plan;
  }

  const std::filesystem::path payload_path = staged_dir / manifest.payload;
  const ManifestError payload_error = verify_payload(manifest, payload_path);
  if (payload_error != ManifestError::none) {
    plan.reason = payload_error;
    return plan;
  }

  plan.choice = BootChoice::staged;
  plan.version = manifest.version;
  plan.payload = payload_path;
  return plan;
}

}  // namespace poko::update
