// D3 (OD-4 P5): the client scene-delivery path against a real loopback HTTP
// server. Pins the happy path (record -> verified chunks -> staged meshes ->
// start_from_bytes) and every mapped failure: a missing record, a missing
// chunk, and a substituted chunk that fails its SHA-256 check.
#include "poko/shell/scene_delivery.hpp"
#include "poko/shell/scene_startup.hpp"

#include "poko/net/frame.hpp"
#include "poko/net/tcp_socket.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef POKO_ARENA_DEMO_PKX_PATH
#define POKO_ARENA_DEMO_PKX_PATH "assets/scenes/arena_demo.pkx"
#endif

namespace {

using poko::shell::DeliveredScene;
using poko::shell::SceneDelivery;
using poko::shell::SceneDeliveryError;

// D4 test anchor and signature: the RFC 8032 §7.1 TEST 1 public key, with a
// signature over this test's exact signed text (word_key "aa" → 0xaa, then
// "man:" + the arena bundle's CID) generated with Node's OpenSSL-backed
// crypto.sign. The production SceneDelivery uses the committed trust anchor;
// tests inject this key through the constructor.
constexpr const char* kTestAnchorHex =
    "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a";
// Valid over word_key 0xaa + "man:" + sha256(assets/scenes/arena_demo.pkx)
// = e9f7ebeb0629591b3ae464dd6db35cf9fd1c3039e76863359e3b3f80028338c4.
constexpr const char* kTestSigHex =
    "e6d242224bbf0c0bcc52b16e50ad8bce94ac52be2e25b304eb49e52d2212f99a"
    "95682abfc076892a461ea767c2f9cd3d01dc4c812a77a6888495287e3fc22d04";

std::vector<std::uint8_t> test_anchor_bytes() {
  std::vector<std::uint8_t> out;
  for (std::size_t i = 0; i < 32; ++i) {
    auto nibble = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      return c - 'a' + 10;
    };
    out.push_back(static_cast<std::uint8_t>(
        (nibble(kTestAnchorHex[2 * i]) << 4) | nibble(kTestAnchorHex[2 * i + 1])));
  }
  return out;
}

bool read_all(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const auto size = in.tellg();
  if (size < 0) return false;
  out.resize(static_cast<std::size_t>(size));
  in.seekg(0, std::ios::beg);
  if (size > 0) in.read(reinterpret_cast<char*>(out.data()), size);
  return in.good() || in.eof();
}

std::string sha256_hex(const std::vector<std::uint8_t>& bytes) {
  const auto digest = poko::net::Sha256::digest(bytes.data(), bytes.size());
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(digest.size() * 2);
  for (const std::uint8_t b : digest) {
    out.push_back(kHex[(b >> 4) & 0xF]);
    out.push_back(kHex[b & 0xF]);
  }
  return out;
}

// One canned response per route; the routes a test does not register answer
// 404 — the honest default a missing record or chunk must hit. A request
// counter lets tests prove a route was never fetched.
struct Route {
  int status = 404;
  std::string body;
};

class LoopbackServer {
 public:
  LoopbackServer() {
    listener_.listen(0);
    thread_ = std::thread([this] { serve(); });
  }
  ~LoopbackServer() {
    stop_ = true;
    thread_.join();
  }

  LoopbackServer(const LoopbackServer&) = delete;
  LoopbackServer& operator=(const LoopbackServer&) = delete;

  [[nodiscard]] std::uint16_t port() const { return listener_.local_port(); }

  void route(const std::string& method_and_path, int status, std::string body) {
    routes_[method_and_path] = Route{status, std::move(body)};
  }

  [[nodiscard]] int hits(const std::string& method_and_path) const {
    const auto it = hits_.find(method_and_path);
    return it != hits_.end() ? it->second : 0;
  }

 private:
  void serve() {
    while (!stop_.load()) {
      if (listener_.wait_readable(50) <= 0) continue;
      auto conn = listener_.accept();
      if (!conn) continue;
      // Read the request head (GETs carry no body).
      std::string raw;
      std::uint8_t buf[2048];
      while (raw.find("\r\n\r\n") == std::string::npos) {
        if (conn->wait_readable(1000) <= 0) break;
        const auto r = conn->read_some(buf, sizeof(buf));
        if (r.bytes == 0) break;
        raw.append(reinterpret_cast<const char*>(buf), r.bytes);
      }
      std::string key;
      {
        const auto sp1 = raw.find(' ');
        const auto sp2 = raw.find(' ', sp1 == std::string::npos ? 0 : sp1 + 1);
        if (sp1 != std::string::npos && sp2 != std::string::npos) {
          key = raw.substr(0, sp1) + " " + raw.substr(sp1 + 1, sp2 - sp1 - 1);  // "METHOD path"
          {
            static std::mutex m;
            std::lock_guard<std::mutex> lock(m);
            ++hits_[key];
          }
        }
      }
      const auto it = routes_.find(key);
      const Route fallback{404, "{\"error\":\"not_found\"}"};
      const Route& route = it != routes_.end() ? it->second : fallback;
      std::string response = "HTTP/1.1 " + std::to_string(route.status) +
                             " X\r\nContent-Type: application/octet-stream\r\nContent-Length: " +
                             std::to_string(route.body.size()) +
                             "\r\nConnection: close\r\n\r\n";
      response += route.body;
      conn->write_all(reinterpret_cast<const std::uint8_t*>(response.data()),
                      response.size(), 5000);
      conn->close();
    }
  }

  poko::net::TcpListener listener_;
  std::thread thread_;
  std::atomic<bool> stop_{false};
  std::map<std::string, Route> routes_;
  mutable std::mutex hits_mutex_;
  std::map<std::string, int> hits_;
};

std::string manifest_body(const std::string& bundle_cid, const std::string& manifest_json,
                          const std::string& sig_hex = kTestSigHex) {
  std::string out = "{\"game_id\":\"d3\",\"live_word\":\"D3Word\",\"live_generation\":1,";
  out += "\"manifest_cid\":\"" + bundle_cid + "\",\"pkb_hash\":\"h\",";
  out += "\"min_client_pos\":0,\"word_key\":\"aa\",\"developer_sig\":\"" + sig_hex + "\"";
  out += ",\"asset_manifest\":" + manifest_json + "}";
  return out;
}

void test_happy_path_verifies_and_stages() {
  std::vector<std::uint8_t> pkx;
  assert(read_all(POKO_ARENA_DEMO_PKX_PATH, pkx));
  const std::string bundle_cid = sha256_hex(pkx);
  const std::vector<std::uint8_t> rock_bytes{'P', 'M', 'E', 'S', ' ', 'r', 'o', 'c', 'k'};
  const std::string rock_cid = sha256_hex(rock_bytes);

  LoopbackServer server;
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(bundle_cid, "{\"rock\":\"" + rock_cid + "\"}"));
  server.route("GET /v1/chunks/" + bundle_cid, 200,
               std::string(pkx.begin(), pkx.end()));
  server.route("GET /v1/chunks/" + rock_cid, 200,
               std::string(rock_bytes.begin(), rock_bytes.end()));

  poko::client::control::HttpControlClient client("127.0.0.1", server.port());
  poko::client::ChunkCache cache;
  const auto cache_dir =
      std::filesystem::temp_directory_path() / "poko-d3-delivery-happy";
  std::filesystem::remove_all(cache_dir);

  const auto anchor = test_anchor_bytes();
  SceneDelivery delivery(client, cache, cache_dir, anchor.data());
  DeliveredScene delivered;
  assert(delivery.fetch_and_verify("D3Word", delivered) == SceneDeliveryError::none);
  assert(delivered.manifest_cid == bundle_cid);
  assert(delivered.pkx_bytes == pkx);

  // The verified chunk is pinned into the patcher cache, keyed by CID.
  assert(cache.contains(bundle_cid));
  assert(cache.is_pinned(bundle_cid));
  assert(cache.contains(rock_cid));

  // The staged mesh file is the verified PMES bytes.
  const auto mesh_file = delivered.mesh_dir / "rock.pmes";
  std::vector<std::uint8_t> staged;
  assert(read_all(mesh_file, staged));
  assert(staged == rock_bytes);

  // The verified bytes start a session — the delivery leg of Join.
  poko::shell::SceneStartupSession session;
  PokoSceneStatus status{};
  assert(session.start_from_bytes(delivered.pkx_bytes.data(), delivered.pkx_bytes.size(),
                                  &status));
  assert(status.code == POKO_SCENE_OK);
  assert(session.entity_count() == 4);

  // A re-join reads from the on-disk cache; corrupt the served chunk so a
  // network fetch would fail hash-verify — delivery must still succeed.
  server.route("GET /v1/chunks/" + bundle_cid, 500, "gone");
  DeliveredScene rejoined;
  assert(delivery.fetch_and_verify("D3Word", rejoined) == SceneDeliveryError::none);
  assert(rejoined.pkx_bytes == pkx);

  std::filesystem::remove_all(cache_dir);
}

void test_missing_record_and_missing_chunk_map_to_errors() {
  std::vector<std::uint8_t> pkx;
  assert(read_all(POKO_ARENA_DEMO_PKX_PATH, pkx));
  const std::string bundle_cid = sha256_hex(pkx);

  LoopbackServer server;
  // No manifest route registered: 404.
  poko::client::control::HttpControlClient client("127.0.0.1", server.port());
  poko::client::ChunkCache cache;
  const auto cache_dir =
      std::filesystem::temp_directory_path() / "poko-d3-delivery-missing";
  std::filesystem::remove_all(cache_dir);

  const auto anchor = test_anchor_bytes();
  SceneDelivery delivery(client, cache, cache_dir, anchor.data());
  DeliveredScene delivered;
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::manifest_not_found);

  // Record present, bundle chunk missing: chunk_not_found.
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(bundle_cid, "null"));
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::chunk_not_found);

  // Record names a malformed CID: invalid_manifest, no fetch at all.
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(std::string(64, 'g'), "null"));
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::invalid_manifest);

  std::filesystem::remove_all(cache_dir);
}

void test_substituted_chunk_is_refused_at_verify() {
  std::vector<std::uint8_t> pkx;
  assert(read_all(POKO_ARENA_DEMO_PKX_PATH, pkx));
  const std::string bundle_cid = sha256_hex(pkx);

  LoopbackServer server;
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(bundle_cid, "null"));
  // The store serves different bytes under the bundle's CID: corruption or
  // substitution. Verify must refuse — never render wrong bytes.
  std::vector<std::uint8_t> wrong = pkx;
  wrong[0] ^= 0xFF;
  server.route("GET /v1/chunks/" + bundle_cid, 200,
               std::string(wrong.begin(), wrong.end()));

  poko::client::control::HttpControlClient client("127.0.0.1", server.port());
  poko::client::ChunkCache cache;
  const auto cache_dir =
      std::filesystem::temp_directory_path() / "poko-d3-delivery-corrupt";
  std::filesystem::remove_all(cache_dir);

  const auto anchor = test_anchor_bytes();
  SceneDelivery delivery(client, cache, cache_dir, anchor.data());
  DeliveredScene delivered;
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::chunk_corrupt);
  assert(delivered.pkx_bytes.empty());
  assert(!cache.contains(bundle_cid));

  std::filesystem::remove_all(cache_dir);
}

void test_tampered_signature_is_refused_before_any_fetch_or_write() {
  std::vector<std::uint8_t> pkx;
  assert(read_all(POKO_ARENA_DEMO_PKX_PATH, pkx));
  const std::string bundle_cid = sha256_hex(pkx);

  // A valid-shaped chunk route exists: if delivery fetched past a failed
  // signature check, these hits would show it. The criterion is zero fetches
  // and zero cache writes on tamper.
  LoopbackServer server;
  std::string tampered_sig = kTestSigHex;
  tampered_sig[7] = tampered_sig[7] == 'a' ? 'b' : 'a';  // one hex nibble
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(bundle_cid, "null", tampered_sig));
  server.route("GET /v1/chunks/" + bundle_cid, 200,
               std::string(pkx.begin(), pkx.end()));

  poko::client::control::HttpControlClient client("127.0.0.1", server.port());
  poko::client::ChunkCache cache;
  const auto cache_dir =
      std::filesystem::temp_directory_path() / "poko-d4-delivery-tamper";
  std::filesystem::remove_all(cache_dir);

  const auto anchor = test_anchor_bytes();
  SceneDelivery delivery(client, cache, cache_dir, anchor.data());
  DeliveredScene delivered;
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::bad_signature);
  assert(delivered.pkx_bytes.empty());

  // No chunk fetch happened, nothing was written: not the patcher cache, not
  // the on-disk chunk store.
  assert(server.hits("GET /v1/chunks/" + bundle_cid) == 0);
  assert(!cache.contains(bundle_cid));
  assert(!std::filesystem::exists(cache_dir / "chunks"));

  // A record whose manifest_cid differs from the signed one is equally a
  // tamper refusal — the signature binds the record, not just the bytes.
  std::string fake_cid(64, 'a');
  server.route("GET /v1/games/D3Word/manifest", 200,
               manifest_body(fake_cid, "null"));  // sig is for the real cid
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::bad_signature);
  assert(server.hits("GET /v1/chunks/" + fake_cid) == 0);

  // A record missing the signature field is malformed, never trusted.
  server.route("GET /v1/games/D3Word/manifest", 200,
               "{\"game_id\":\"d3\",\"manifest_cid\":\"" + bundle_cid +
                   "\",\"word_key\":\"aa\"}");
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::invalid_manifest);
  assert(server.hits("GET /v1/chunks/" + bundle_cid) == 0);

  std::filesystem::remove_all(cache_dir);
}

}  // namespace

int main() {
  test_happy_path_verifies_and_stages();
  test_missing_record_and_missing_chunk_map_to_errors();
  test_substituted_chunk_is_refused_at_verify();
  test_tampered_signature_is_refused_before_any_fetch_or_write();
  std::printf("scene_delivery_test: all checks passed\n");
  return 0;
}
