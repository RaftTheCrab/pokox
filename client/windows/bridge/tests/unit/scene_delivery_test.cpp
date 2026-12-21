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
// 404 — the honest default a missing record or chunk must hit.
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
};

std::string manifest_body(const std::string& bundle_cid, const std::string& manifest_json) {
  std::string out = "{\"game_id\":\"d3\",\"live_word\":\"D3Word\",\"live_generation\":1,";
  out += "\"manifest_cid\":\"" + bundle_cid + "\",\"pkb_hash\":\"h\",";
  out += "\"min_client_pos\":0,\"word_key\":\"aa\",\"developer_sig\":\"cc\"";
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

  SceneDelivery delivery(client, cache, cache_dir);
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

  SceneDelivery delivery(client, cache, cache_dir);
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

  SceneDelivery delivery(client, cache, cache_dir);
  DeliveredScene delivered;
  assert(delivery.fetch_and_verify("D3Word", delivered) ==
         SceneDeliveryError::chunk_corrupt);
  assert(delivered.pkx_bytes.empty());
  assert(!cache.contains(bundle_cid));

  std::filesystem::remove_all(cache_dir);
}

}  // namespace

int main() {
  test_happy_path_verifies_and_stages();
  test_missing_record_and_missing_chunk_map_to_errors();
  test_substituted_chunk_is_refused_at_verify();
  std::printf("scene_delivery_test: all checks passed\n");
  return 0;
}
