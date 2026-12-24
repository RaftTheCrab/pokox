// PUB-04: published artifacts are stored under the SHA-256 of their bytes,
// identical bytes dedupe to a single object, and a read never serves bytes
// that no longer hash to their cid. The store's cids are cross-checked
// against the update manifest's independent file hash.
#include "poko/publishing/object_store.hpp"

#include "poko/update/manifest.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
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

using poko::publishing::ByteRange;
using poko::publishing::ContentStore;
using poko::publishing::is_cid;
using poko::publishing::kDefaultContentType;
using poko::publishing::r2_object_uri;
using poko::publishing::StoreError;
using poko::publishing::store_error_name;

// sha256("hello world"), the cross-check for the runtime hash below.
constexpr std::string_view kHelloWorldCid =
    "b94d27b9934d3e08a52e52d7da7dabfac484efe37a5380ee9088f7ace2efcde9";

std::vector<std::uint8_t> bytes_of(std::string_view text) {
  return {text.begin(), text.end()};
}

struct TempRoot {
  std::filesystem::path path;

  TempRoot() {
    path = std::filesystem::temp_directory_path() /
           ("poko-pub4-test-" + std::to_string(GetCurrentProcessId()) + "-" +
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

std::filesystem::path write_file(const std::filesystem::path& path, std::string_view bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return path;
}

std::string read_text(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return text;
}

std::string hash_of_file(const std::filesystem::path& path) {
  return poko::update::file_sha256_hex(path);
}

std::filesystem::path object_file(const std::filesystem::path& root, std::string_view cid) {
  return root / std::string_view(cid.substr(0, 2)) / std::string(cid);
}

std::vector<std::filesystem::path> object_files(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> files;
  std::error_code error;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root, error)) {
    const std::string name = entry.path().filename().string();
    if (name.size() > 10 && name.compare(name.size() - 10, 10, ".meta.json") == 0) continue;
    if (name.find(".tmp") != std::string::npos) continue;
    if (is_cid(name) && entry.is_regular_file(error)) files.push_back(entry.path());
  }
  return files;
}

void cids_and_r2_uris_are_validated() {
  CHECK(is_cid(kHelloWorldCid));
  CHECK(!is_cid("B94D27B9934D3E08A52E52D7DA7DABFAC484EFE37A5380EE9088F7ACE2EFCDE9"));
  CHECK(!is_cid("b94d27b9934d3e08a52e52d7da7dabfac484efe37a5380ee9088f7ace2efcde"));
  CHECK(!is_cid("g94d27b9934d3e08a52e52d7da7dabfac484efe37a5380ee9088f7ace2efcde9"));
  CHECK(!is_cid(""));
  CHECK(r2_object_uri(kHelloWorldCid) == "r2://poko-games/" + std::string(kHelloWorldCid));
  CHECK(r2_object_uri("not-a-cid").empty());
  CHECK(std::string_view(store_error_name(StoreError::hash_mismatch)) == "hash_mismatch");
  CHECK(std::string_view(store_error_name(StoreError::none)) == "none");
}

void put_names_bytes_by_their_sha256() {
  TempRoot root;
  ContentStore store(root.path);
  const auto expected =
      hash_of_file(write_file(root.path / "expected.bin", "hello world"));
  const auto result = store.put(bytes_of("hello world"), "application/octet-stream");
  CHECK(result.error == StoreError::none);
  CHECK(result.cid == expected);
  CHECK(result.cid == kHelloWorldCid);
  CHECK(result.size == 11);
  CHECK(!result.deduped);
  CHECK(store.stats().puts == 1);
  CHECK(store.stats().bytes_stored == 11);
  const auto object = object_file(root.path, result.cid);
  CHECK(std::filesystem::exists(object));
  CHECK(read_text(object) == "hello world");
}

void same_bytes_dedupe_to_one_object() {
  TempRoot root;
  ContentStore store(root.path);
  const auto payload = bytes_of("shared chunk");
  const auto first = store.put(payload, "audio/opus");
  const auto before = std::filesystem::last_write_time(object_file(root.path, first.cid));
  const auto second = store.put(payload, "audio/opus");
  const auto after = std::filesystem::last_write_time(object_file(root.path, first.cid));
  CHECK(second.error == StoreError::none);
  CHECK(second.cid == first.cid);
  CHECK(second.deduped);
  CHECK(before == after);  // dedupe must not rewrite the object
  CHECK(store.stats().puts == 2);
  CHECK(store.stats().deduped == 1);
  CHECK(store.stats().bytes_saved == payload.size());
  CHECK(object_files(root.path).size() == 1);
}

void a_second_store_on_the_same_root_dedupes() {
  TempRoot root;
  const auto payload = bytes_of("cross-publish chunk");
  ContentStore first(root.path);
  const auto a = first.put(payload, "");
  ContentStore second(root.path);
  const auto b = second.put(payload, "");
  CHECK(a.cid == b.cid);
  CHECK(b.deduped);
  CHECK(second.stats().bytes_saved == payload.size());
  CHECK(object_files(root.path).size() == 1);
  const auto head = second.head(b.cid);
  CHECK(head.has_value());
  CHECK(head->content_type == std::string(kDefaultContentType));
}

void different_bytes_do_not_dedupe() {
  TempRoot root;
  ContentStore store(root.path);
  const auto first = store.put(bytes_of("chunk-a"), "");
  const auto second = store.put(bytes_of("chunk-b"), "");
  CHECK(first.cid != second.cid);
  CHECK(!second.deduped);
  CHECK(store.stats().puts == 2);
  CHECK(store.stats().deduped == 0);
  CHECK(object_files(root.path).size() == 2);
}

void content_type_is_metadata_and_normalized() {
  TempRoot root;
  ContentStore store(root.path);
  const auto put = store.put(bytes_of("opus frame"), "  AUDIO/Opus ; codecs=opus ");
  CHECK(put.error == StoreError::none);
  const auto head = store.head(put.cid);
  CHECK(head.has_value());
  CHECK(head->content_type == "audio/opus");
  CHECK(head->size == 10);
  // Same bytes, different declared type: still one object, metadata refreshed.
  const auto again = store.put(bytes_of("opus frame"), "audio/ogg");
  CHECK(again.deduped);
  const auto refreshed = store.head(again.cid);
  CHECK(refreshed.has_value());
  CHECK(refreshed->content_type == "audio/ogg");
  CHECK(object_files(root.path).size() == 1);
}

void get_verifies_the_hash() {
  TempRoot root;
  ContentStore store(root.path);
  const auto payload = bytes_of("verified bytes");
  const auto put = store.put(payload, "");
  std::vector<std::uint8_t> out;
  CHECK(store.get(put.cid, out) == StoreError::none);
  CHECK(out == payload);

  // Flip one byte behind the store's back.
  const auto object = object_file(root.path, put.cid);
  {
    std::fstream file(object, std::ios::binary | std::ios::in | std::ios::out);
    char first = 0;
    file.read(&first, 1);
    first = static_cast<char>(first ^ 0x01);
    file.seekp(0);
    file.write(&first, 1);
  }
  CHECK(store.get(put.cid, out) == StoreError::hash_mismatch);
  CHECK(out.empty());
  const auto damaged = store.verify_all();
  CHECK(damaged.size() == 1);
  CHECK(!damaged.empty() && damaged.front() == put.cid);

  // The next put repairs the object instead of trusting the damaged name.
  const auto repaired = store.put(payload, "");
  CHECK(!repaired.deduped);
  CHECK(store.get(put.cid, out) == StoreError::none);
  CHECK(out == payload);
  CHECK(store.verify_all().empty());
}

void reads_reject_bad_and_missing_cids() {
  TempRoot root;
  ContentStore store(root.path);
  std::vector<std::uint8_t> out;
  CHECK(store.get("not-a-cid", out) == StoreError::invalid_cid);
  CHECK(store.get_range("not-a-cid", {0, 0}, out) == StoreError::invalid_cid);
  const std::string missing(64, 'a');
  CHECK(store.get(missing, out) == StoreError::not_found);
  CHECK(store.get_range(missing, {0, 1}, out) == StoreError::not_found);
  CHECK(!store.head(missing).has_value());
  CHECK(!store.head("nope").has_value());
}

void ranges_serve_stream_windows() {
  TempRoot root;
  ContentStore store(root.path);
  std::vector<std::uint8_t> payload(16);
  for (std::size_t i = 0; i < payload.size(); ++i) {
    payload[i] = static_cast<std::uint8_t>(i);
  }
  const auto put = store.put(payload, "audio/opus");
  std::vector<std::uint8_t> out;
  CHECK(store.get_range(put.cid, {4, 8}, out) == StoreError::none);
  CHECK(out.size() == 8 && out.front() == 4 && out.back() == 11);
  CHECK(store.get_range(put.cid, {0, 16}, out) == StoreError::none);
  CHECK(out == payload);
  CHECK(store.get_range(put.cid, {16, 0}, out) == StoreError::none);
  CHECK(out.empty());
  CHECK(store.get_range(put.cid, {15, 1}, out) == StoreError::none);
  CHECK(out.size() == 1 && out[0] == 15);
  CHECK(store.get_range(put.cid, {16, 1}, out) == StoreError::invalid_range);
  CHECK(store.get_range(put.cid, {20, 0}, out) == StoreError::invalid_range);
}

void put_refuses_objects_over_the_cap() {
  TempRoot root;
  ContentStore store(root.path, 8);
  const auto too_big = store.put(bytes_of("123456789"), "");
  CHECK(too_big.error == StoreError::too_large);
  CHECK(too_big.cid.empty());
  CHECK(store.stats().puts == 0);
  CHECK(object_files(root.path).empty());
  const auto fits = store.put(bytes_of("12345678"), "");
  CHECK(fits.error == StoreError::none);
  CHECK(object_files(root.path).size() == 1);
}

void empty_bytes_are_a_valid_object() {
  TempRoot root;
  ContentStore store(root.path);
  const auto result = store.put({}, "");
  CHECK(result.error == StoreError::none);
  CHECK(result.cid == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(result.size == 0);
  CHECK(!result.deduped);
  std::vector<std::uint8_t> out{1};
  CHECK(store.get(result.cid, out) == StoreError::none);
  CHECK(out.empty());
  const auto again = store.put({}, "");
  CHECK(again.deduped);
  CHECK(store.verify_all().empty());
}

void objects_read_without_a_sidecar() {
  TempRoot root;
  ContentStore store(root.path);
  const auto payload = bytes_of("sidecar-free");
  const auto put = store.put(payload, "audio/opus");
  std::filesystem::path meta = object_file(root.path, put.cid);
  meta += ".meta.json";
  std::error_code error;
  std::filesystem::remove(meta, error);
  const auto head = store.head(put.cid);
  CHECK(head.has_value());
  CHECK(head->size == payload.size());
  CHECK(head->content_type == std::string(kDefaultContentType));
  std::vector<std::uint8_t> out;
  CHECK(store.get(put.cid, out) == StoreError::none);
  CHECK(out == payload);
}

}  // namespace

int main() {
  cids_and_r2_uris_are_validated();
  put_names_bytes_by_their_sha256();
  same_bytes_dedupe_to_one_object();
  a_second_store_on_the_same_root_dedupes();
  different_bytes_do_not_dedupe();
  content_type_is_metadata_and_normalized();
  get_verifies_the_hash();
  reads_reject_bad_and_missing_cids();
  ranges_serve_stream_windows();
  put_refuses_objects_over_the_cap();
  empty_bytes_are_a_valid_object();
  objects_read_without_a_sidecar();
  if (failures > 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  return 0;
}
