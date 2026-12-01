#include "poko/publishing/object_store.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

#ifndef NT_SUCCESS
#define NT_SUCCESS(status) (((NTSTATUS)(status)) >= 0)
#endif

namespace poko::publishing {

namespace {

constexpr std::size_t kCidLength = 64;

const char* error_names[] = {
    "none",        "invalid_cid",  "not_found", "invalid_range",
    "hash_mismatch", "too_large",  "io_error",
};

std::string to_lower_hex(const std::uint8_t* bytes, std::size_t count) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(count * 2);
  for (std::size_t i = 0; i < count; ++i) {
    out.push_back(kDigits[bytes[i] >> 4]);
    out.push_back(kDigits[bytes[i] & 0xF]);
  }
  return out;
}

// BCryptHashData declares its buffer `PUCHAR` but never writes to it.
bool sha256_of(std::span<const std::uint8_t> bytes, std::array<std::uint8_t, 32>& digest) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
    return false;
  }
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = NT_SUCCESS(BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0));
  if (ok && !bytes.empty()) {
    ok = NT_SUCCESS(BCryptHashData(
        hash, reinterpret_cast<PUCHAR>(const_cast<std::uint8_t*>(bytes.data())),
        static_cast<ULONG>(bytes.size()), 0));
  }
  if (ok) {
    ok = NT_SUCCESS(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0));
  }
  if (hash != nullptr) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

// Same normalization the submission gate applies to its declared types:
// parameters stripped, whitespace removed, lowercased.
std::string normalize_media_type(std::string_view value) {
  const std::size_t semicolon = value.find(';');
  if (semicolon != std::string_view::npos) value = value.substr(0, semicolon);
  std::string out;
  out.reserve(value.size());
  for (const char character : value) {
    if (character == ' ' || character == '\t') continue;
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
  }
  return out;
}

void append_json_string(std::string& out, std::string_view value) {
  out.push_back('"');
  for (const char character : value) {
    switch (character) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(character) < 0x20) {
          char escape[7];
          std::snprintf(escape, sizeof(escape), "\\u%04x",
                        static_cast<unsigned>(static_cast<unsigned char>(character)));
          out += escape;
        } else {
          out.push_back(character);
        }
    }
  }
  out.push_back('"');
}

struct ObjectMeta {
  std::uint64_t size = 0;
  std::string content_type;
};

// The sidecar is advisory metadata: anything unreadable or malformed just
// means "unknown", and callers fall back to the object itself.
std::optional<ObjectMeta> read_meta(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::string text(4097, '\0');
  in.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(in.gcount()));
  if (text.size() > 4096) return std::nullopt;

  ObjectMeta meta;
  // The store writes this file, so field order is known; a missing or
  // unparsable field only costs the metadata, never the object.
  const std::size_t size_key = text.find("\"size\"");
  if (size_key != std::string::npos) {
    const std::size_t colon = text.find(':', size_key + 6);
    if (colon != std::string::npos) {
      std::size_t begin = colon + 1;
      while (begin < text.size() && text[begin] == ' ') ++begin;
      std::uint64_t value = 0;
      const char* first = text.data() + begin;
      const char* last = text.data() + text.size();
      const auto parsed = std::from_chars(first, last, value);
      if (parsed.ec == std::errc{} && parsed.ptr != first) {
        const char next = parsed.ptr != last ? *parsed.ptr : '\0';
        if (next == ',' || next == '}' || next == '\0') {
          meta.size = value;
        }
      }
    }
  }
  const std::size_t type_key = text.find("\"content_type\"");
  if (type_key != std::string::npos) {
    const std::size_t quote = text.find('"', type_key + 14);
    if (quote != std::string::npos) {
      std::string value;
      std::size_t at = quote + 1;
      while (at < text.size() && text[at] != '"') {
        if (text[at] == '\\' && at + 1 < text.size()) {
          const char escaped = text[at + 1];
          switch (escaped) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            default: value.push_back(escaped); break;
          }
          at += 2;
        } else {
          value.push_back(text[at]);
          ++at;
        }
      }
      meta.content_type = std::move(value);
    }
  }
  return meta;
}

// Atomic-enough sidecar write: a torn file is re-detected as unreadable by
// read_meta, and the object bytes never depend on it.
bool write_meta(const std::filesystem::path& path, std::uint64_t size,
                std::string_view content_type, std::string_view etag) {
  std::string text;
  text.reserve(128 + content_type.size());
  text += "{\"size\":";
  text += std::to_string(size);
  text += ",\"content_type\":";
  append_json_string(text, content_type);
  text += ",\"etag\":";
  append_json_string(text, etag);
  text += "}\n";

  std::filesystem::path temp = path;
  temp += ".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (!out) return false;
  }
  std::error_code ignored;
  std::filesystem::remove(path, ignored);  // Windows rename will not replace.
  std::error_code error;
  std::filesystem::rename(temp, path, error);
  return !error;
}

constexpr std::uint64_t kReadAll = ~std::uint64_t{0};

std::optional<std::vector<std::uint8_t>> read_file(
    const std::filesystem::path& path, std::uint64_t limit, std::uint64_t skip) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  if (skip != 0) in.seekg(static_cast<std::streamoff>(skip));
  if (!in) return std::nullopt;
  std::vector<std::uint8_t> out;
  if (limit != kReadAll) out.reserve(static_cast<std::size_t>(limit));
  std::array<std::uint8_t, 64 << 10> buffer{};
  while (out.size() < limit) {
    in.read(reinterpret_cast<char*>(buffer.data()),
            static_cast<std::streamsize>(buffer.size()));
    const std::size_t got = static_cast<std::size_t>(in.gcount());
    if (got == 0) break;
    const std::size_t room = static_cast<std::size_t>(limit - out.size());
    out.insert(out.end(), buffer.data(), buffer.data() + std::min(got, room));
    if (got < buffer.size()) break;
  }
  if (in.bad()) return std::nullopt;
  return out;
}

}  // namespace

const char* store_error_name(StoreError error) { return error_names[static_cast<int>(error)]; }

bool is_cid(std::string_view text) {
  if (text.size() != kCidLength) return false;
  for (const char character : text) {
    const bool ok = (character >= '0' && character <= '9') ||
                    (character >= 'a' && character <= 'f');
    if (!ok) return false;
  }
  return true;
}

std::string r2_object_uri(std::string_view cid) {
  if (!is_cid(cid)) return {};
  std::string out = "r2://";
  out += kR2Bucket;
  out += '/';
  out += cid;
  return out;
}

ContentStore::ContentStore(std::filesystem::path root, std::uint64_t max_object_bytes)
    : root_(std::move(root)), max_object_bytes_(max_object_bytes) {}

std::filesystem::path ContentStore::object_path(std::string_view cid) const {
  // First hex byte shards the mirror; on R2 the keys stay flat.
  return root_ / std::string_view(cid.substr(0, 2)) / std::string(cid);
}

std::filesystem::path ContentStore::meta_path(std::string_view cid) const {
  std::string name(cid);
  name += ".meta.json";
  return root_ / std::string_view(cid.substr(0, 2)) / name;
}

PutResult ContentStore::put(std::span<const std::uint8_t> bytes, std::string_view content_type) {
  PutResult result;
  if (bytes.size() > max_object_bytes_) {
    result.size = bytes.size();
    result.error = StoreError::too_large;
    return result;
  }
  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of(bytes, digest)) {
    result.size = bytes.size();
    result.error = StoreError::io_error;
    return result;
  }
  result.cid = to_lower_hex(digest.data(), digest.size());
  result.size = bytes.size();

  std::string media_type = normalize_media_type(content_type);
  if (media_type.empty()) media_type = std::string(kDefaultContentType);

  const std::filesystem::path shard = root_ / std::string_view(result.cid.substr(0, 2));
  std::error_code ignored;
  std::filesystem::create_directories(shard, ignored);
  const std::filesystem::path object = object_path(result.cid);
  const std::filesystem::path meta = meta_path(result.cid);

  const std::optional<ObjectMeta> existing = read_meta(meta);
  if (existing.has_value() && existing->size == bytes.size()) {
    // Verified dedupe: the claimed hit must still hash true. A corrupted
    // object fails here and is rewritten below instead of being served.
    const auto current = read_file(object, bytes.size() + 1, 0);
    if (current.has_value() && current->size() == bytes.size() &&
        std::equal(bytes.begin(), bytes.end(), current->begin())) {
      result.deduped = true;
      ++stats_.puts;
      ++stats_.deduped;
      stats_.bytes_saved += bytes.size();
      if (existing->content_type != media_type) {
        const std::string etag = "\"" + result.cid + "\"";
        write_meta(meta, bytes.size(), media_type, etag);
      }
      return result;
    }
  }

  std::filesystem::path temp = object;
  temp += ".tmp." + std::to_string(GetCurrentProcessId());
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) {
      result.error = StoreError::io_error;
      return result;
    }
    if (!bytes.empty()) {
      out.write(reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    }
    out.close();
    if (!out) {
      result.error = StoreError::io_error;
      return result;
    }
  }
  std::filesystem::remove(object, ignored);  // Windows rename will not replace.
  std::error_code error;
  std::filesystem::rename(temp, object, error);
  if (error) {
    result.error = StoreError::io_error;
    return result;
  }

  const std::string etag = "\"" + result.cid + "\"";
  write_meta(meta, bytes.size(), media_type, etag);
  ++stats_.puts;
  stats_.bytes_stored += bytes.size();
  return result;
}

std::optional<ObjectHead> ContentStore::head(std::string_view cid) const {
  if (!is_cid(cid)) return std::nullopt;
  const std::filesystem::path object = object_path(cid);
  const std::optional<ObjectMeta> meta = read_meta(meta_path(cid));
  if (meta.has_value()) {
    std::error_code ignored;
    if (!std::filesystem::exists(object, ignored)) return std::nullopt;
    ObjectHead head;
    head.cid = std::string(cid);
    head.content_type = meta->content_type;
    head.size = meta->size;
    return head;
  }
  std::error_code error;
  const auto size = std::filesystem::file_size(object, error);
  if (error) return std::nullopt;
  ObjectHead head;
  head.cid = std::string(cid);
  head.content_type = std::string(kDefaultContentType);
  head.size = size;
  return head;
}

StoreError ContentStore::get(std::string_view cid, std::vector<std::uint8_t>& out) const {
  out.clear();
  if (!is_cid(cid)) return StoreError::invalid_cid;
  auto bytes = read_file(object_path(cid), kReadAll, 0);
  if (!bytes.has_value()) return StoreError::not_found;
  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of(*bytes, digest) || to_lower_hex(digest.data(), digest.size()) != cid) {
    out.clear();
    return StoreError::hash_mismatch;
  }
  out = std::move(*bytes);
  return StoreError::none;
}

StoreError ContentStore::get_range(std::string_view cid, ByteRange range,
                                   std::vector<std::uint8_t>& out) const {
  out.clear();
  if (!is_cid(cid)) return StoreError::invalid_cid;
  std::error_code error;
  const auto size = std::filesystem::file_size(object_path(cid), error);
  if (error) return StoreError::not_found;
  if (range.offset > size || range.length > size - range.offset) {
    return StoreError::invalid_range;
  }
  auto bytes = read_file(object_path(cid), range.length, range.offset);
  if (!bytes.has_value() || bytes->size() != range.length) return StoreError::io_error;
  out = std::move(*bytes);
  return StoreError::none;
}

std::vector<std::string> ContentStore::verify_all() const {
  std::vector<std::string> bad;
  std::error_code error;
  std::filesystem::recursive_directory_iterator it(root_, error);
  if (error) return bad;  // Missing or unreadable root: no objects at all.
  for (const auto& entry : it) {
    if (entry.is_directory(error)) continue;
    const std::string name = entry.path().filename().string();
    // Sidecars and in-flight temporaries are not objects.
    if (name.size() > 10 && name.compare(name.size() - 10, 10, ".meta.json") == 0) continue;
    if (name.find(".tmp") != std::string::npos) continue;
    if (!is_cid(name)) continue;
    auto bytes = read_file(entry.path(), kReadAll, 0);
    if (!bytes.has_value()) {
      bad.push_back(name);
      continue;
    }
    std::array<std::uint8_t, 32> digest{};
    if (!sha256_of(*bytes, digest) || to_lower_hex(digest.data(), digest.size()) != name) {
      bad.push_back(name);
    }
  }
  return bad;
}

}  // namespace poko::publishing
