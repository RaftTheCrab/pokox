#include "poko/shell/scene_delivery.hpp"

#include "ed25519_verify.h"
#include "poko/foundation/json.hpp"
#include "poko/net/frame.hpp"
#include "poko_release_anchor.h"

#include <fstream>

namespace poko::shell {
namespace {

bool is_cid(std::string_view text) {
  if (text.size() != 64) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

bool read_file(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const auto size = in.tellg();
  if (size < 0) return false;
  out.resize(static_cast<std::size_t>(size));
  in.seekg(0, std::ios::beg);
  if (size > 0) {
    in.read(reinterpret_cast<char*>(out.data()), size);
  }
  return static_cast<std::size_t>(in.gcount()) == out.size();
}

// A mesh key is a staged file name; refuse anything that could escape the
// staging directory, whatever the server validated upstream.
bool is_safe_mesh_key(std::string_view key) {
  if (key.empty() || key.size() > 64) return false;
  if (key == "." || key == "..") return false;
  for (const char c : key) {
    if (c == '/' || c == '\\' || c == '\0') return false;
  }
  return true;
}

std::vector<std::uint8_t> from_hex(std::string_view text) {
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  if (text.size() % 2 != 0) return {};
  std::vector<std::uint8_t> out;
  out.reserve(text.size() / 2);
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const int hi = nibble(text[i]);
    const int lo = nibble(text[i + 1]);
    if (hi < 0 || lo < 0) return {};
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return out;
}

bool write_file(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  if (!bytes.empty()) {
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  }
  return out.good();
}

std::vector<std::uint8_t> to_bytes(const std::string& text) {
  return {text.begin(), text.end()};
}

}  // namespace

const char* scene_delivery_error_name(SceneDeliveryError error) {
  switch (error) {
    case SceneDeliveryError::none: return "none";
    case SceneDeliveryError::invalid_argument: return "invalid_argument";
    case SceneDeliveryError::manifest_not_found: return "manifest_not_found";
    case SceneDeliveryError::invalid_manifest: return "invalid_manifest";
    case SceneDeliveryError::chunk_not_found: return "chunk_not_found";
    case SceneDeliveryError::chunk_corrupt: return "chunk_corrupt";
    case SceneDeliveryError::http_error: return "http_error";
    case SceneDeliveryError::io_error: return "io_error";
  }
  return "unknown";
}

SceneDelivery::SceneDelivery(const poko::client::control::HttpControlClient& control,
                             poko::client::ChunkCache& cache,
                             std::filesystem::path cache_dir,
                             const std::uint8_t* release_pubkey)
    : control_(&control), cache_(&cache) {
  chunks_dir_ = cache_dir / "chunks";
  mesh_dir_ = cache_dir / "mesh";
  if (release_pubkey != nullptr) {
    std::copy(release_pubkey, release_pubkey + release_pubkey_.size(),
              release_pubkey_.begin());
  } else if (!poko::release::release_pubkey_raw(release_pubkey_)) {
    // A malformed committed anchor is a build-data error; verification must
    // never silently pass, so mark the anchor unusable (all-zeros fails every
    // Ed25519 check).
    release_pubkey_.fill(0);
  }
}

SceneDeliveryError SceneDelivery::verified_chunk(const std::string& cid,
                                                 std::vector<std::uint8_t>& out) {
  if (!is_cid(cid)) return SceneDeliveryError::invalid_manifest;

  // Re-joins skip the network: a chunk stored by an earlier join is read
  // from disk — and still hash-verified, so a corrupted cache entry is a
  // refusal, never a render of wrong bytes.
  const auto cached_path = chunks_dir_ / (cid + ".chunk");
  const bool from_cache = read_file(cached_path, out);
  if (from_cache) {
    cache_->access(cid);  // recency only
  } else {
    const auto res = control_->request("GET", std::string("/v1/chunks/") + cid,
                                       {}, /*timeout_ms=*/10000);
    if (res.status_code == 404) return SceneDeliveryError::chunk_not_found;
    if (!res.ok()) return SceneDeliveryError::http_error;
    out = to_bytes(res.body);
  }

  const auto digest = poko::net::Sha256::digest(out.data(), out.size());
  std::string actual;
  actual.reserve(digest.size() * 2);
  static constexpr char kHex[] = "0123456789abcdef";
  for (const std::uint8_t b : digest) {
    actual.push_back(kHex[(b >> 4) & 0xF]);
    actual.push_back(kHex[b & 0xF]);
  }
  if (actual != cid) {
    // A refused chunk hands back nothing: the caller can never see — let
    // alone render — bytes that failed their CID check.
    out.clear();
    return SceneDeliveryError::chunk_corrupt;
  }

  if (cache_->put(cid, out.size(), /*pin=*/true) != poko::client::CacheError::none) {
    return SceneDeliveryError::io_error;
  }
  if (!from_cache) {
    std::error_code ec;
    std::filesystem::create_directories(chunks_dir_, ec);
    if (ec || !write_file(cached_path, out)) return SceneDeliveryError::io_error;
  }
  return SceneDeliveryError::none;
}

SceneDeliveryError SceneDelivery::fetch_and_verify(std::string_view word,
                                                   DeliveredScene& out) {
  if (word.empty()) return SceneDeliveryError::invalid_argument;

  // 1. The release record, by live word — the word the player browsed.
  const auto res = control_->request(
      "GET", std::string("/v1/games/") + std::string(word) + "/manifest",
      {}, /*timeout_ms=*/10000);
  if (res.status_code == 404) return SceneDeliveryError::manifest_not_found;
  if (!res.ok()) return SceneDeliveryError::http_error;

  poko::json::Value root;
  std::string parse_err;
  poko::json::Parser parser(res.body.data(), res.body.size());
  if (!parser.parse(&root, &parse_err) || !root.is(poko::json::Value::Type::Object)) {
    return SceneDeliveryError::invalid_manifest;
  }
  const auto* cid_val = root.get("manifest_cid");
  if (!cid_val || !cid_val->is(poko::json::Value::Type::String) ||
      !is_cid(cid_val->text)) {
    return SceneDeliveryError::invalid_manifest;
  }
  out.manifest_cid = cid_val->text;

  // 2. D4: verify the record's Ed25519 `developer_sig` over
  // word_key + "man:" + manifest_cid against the committed trust anchor —
  // BEFORE any chunk is fetched, cached, or staged. A bad signature refuses
  // with no cache writes: a compromised registry cannot serve re-signed
  // lies, and its bytes never reach the patcher cache.
  const auto* word_key_val = root.get("word_key");
  const auto* sig_val = root.get("developer_sig");
  if (!word_key_val || !word_key_val->is(poko::json::Value::Type::String) ||
      !sig_val || !sig_val->is(poko::json::Value::Type::String)) {
    return SceneDeliveryError::invalid_manifest;
  }
  const auto word_key = from_hex(word_key_val->text);
  const auto signature = from_hex(sig_val->text);
  if (word_key.empty() || signature.size() != 64) {
    return SceneDeliveryError::invalid_manifest;
  }
  std::vector<std::uint8_t> signed_text = word_key;
  const std::string sig_domain = "man:";
  signed_text.insert(signed_text.end(), sig_domain.begin(), sig_domain.end());
  signed_text.insert(signed_text.end(), out.manifest_cid.begin(),
                     out.manifest_cid.end());
  if (pokox_ed25519_verify(signature.data(), signed_text.data(),
                           static_cast<unsigned long long>(signed_text.size()),
                           release_pubkey_.data()) != 1) {
    return SceneDeliveryError::bad_signature;
  }

  // 3. The bundle chunk: fetched or cache-read, sha256-verified against its
  // CID before anything downstream can see it.
  out.pkx_bytes.clear();
  if (const auto err = verified_chunk(out.manifest_cid, out.pkx_bytes);
      err != SceneDeliveryError::none) {
    return err;
  }

  // 4. Mesh resolution from the manifest mapping: every mesh key the record
  // names gets its verified PMES staged as mesh_dir/<key>.pmes — the
  // renderer's mesh dir, so a mesh key binds to published bytes, not to
  // local fixture files.
  out.mesh_dir = mesh_dir_;
  const auto* manifest_val = root.get("asset_manifest");
  if (manifest_val && manifest_val->is(poko::json::Value::Type::Object)) {
    std::error_code ec;
    std::filesystem::create_directories(mesh_dir_, ec);
    if (ec) return SceneDeliveryError::io_error;
    for (const auto& member : manifest_val->members) {
      if (!is_cid(member.second.text) || !is_safe_mesh_key(member.first)) {
        return SceneDeliveryError::invalid_manifest;
      }
      std::vector<std::uint8_t> pmes;
      if (const auto err = verified_chunk(member.second.text, pmes);
          err != SceneDeliveryError::none) {
        return err;
      }
      const std::filesystem::path mesh_path = mesh_dir_ / (member.first + ".pmes");
      if (!write_file(mesh_path, pmes)) return SceneDeliveryError::io_error;
    }
  }
  return SceneDeliveryError::none;
}

}  // namespace poko::shell
