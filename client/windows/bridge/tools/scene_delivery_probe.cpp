// D3 (OD-4 P5): the client-side scene delivery probe. The e2e harness (and an
// operator dogfooding a publish) run this against a control plane: it fetches
// the game's release record by word, downloads and hash-verifies every chunk,
// starts a SceneStartupSession from the verified bytes, and — with
// --reference-pkx — proves the delivered scene is state-identical to the same
// scene loaded from a local file.
//
// Exit 0 + `POKO_SCENE_DELIVERY_OK` on success; any failure is a nonzero
// exit with the mapped delivery error on the last line.
#include "poko/client/chunk_cache.hpp"
#include "poko/net/frame.hpp"
#include "poko/shell/scene_delivery.hpp"
#include "poko/shell/scene_startup.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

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

}  // namespace

int main(int argc, char** argv) {
  std::string host = "127.0.0.1";
  int port = 8787;
  std::string word;
  std::string cache_dir;
  std::string reference_pkx;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--control-host" && i + 1 < argc) {
      host = argv[++i];
    } else if (arg == "--control-port" && i + 1 < argc) {
      port = std::atoi(argv[++i]);
    } else if (arg == "--word" && i + 1 < argc) {
      word = argv[++i];
    } else if (arg == "--cache-dir" && i + 1 < argc) {
      cache_dir = argv[++i];
    } else if (arg == "--reference-pkx" && i + 1 < argc) {
      reference_pkx = argv[++i];
    } else {
      std::fprintf(stderr, "unknown or incomplete argument: %s\n", std::string(arg).c_str());
      return 2;
    }
  }
  if (word.empty() || cache_dir.empty()) {
    std::fprintf(stderr,
                 "usage: pokox_scene_delivery_probe --word <word> --cache-dir <dir> "
                 "[--control-host <h>] [--control-port <p>] [--reference-pkx <file.pkx>]\n");
    return 2;
  }

  poko::client::control::HttpControlClient client(host, static_cast<std::uint16_t>(port));
  poko::client::ChunkCache cache;
  poko::shell::SceneDelivery delivery(client, cache, cache_dir);

  poko::shell::DeliveredScene delivered;
  const auto err = delivery.fetch_and_verify(word, delivered);
  if (err != poko::shell::SceneDeliveryError::none) {
    std::printf("POKO_SCENE_DELIVERY_FAIL error=%s\n",
                poko::shell::scene_delivery_error_name(err));
    return 1;
  }

  // The delivery leg of Join: start the session from the verified bytes.
  poko::shell::SceneStartupSession session;
  PokoSceneStatus status{};
  if (!session.start_from_bytes(delivered.pkx_bytes.data(), delivered.pkx_bytes.size(),
                                &status)) {
    std::printf("POKO_SCENE_DELIVERY_FAIL error=start_from_bytes status=%d\n",
                static_cast<int>(status.code));
    return 1;
  }

  std::printf("POKO_SCENE_DELIVERY_OK entities=%zu pkx_sha256=%s mesh_dir=%s\n",
              session.entity_count(), sha256_hex(delivered.pkx_bytes).c_str(),
              delivered.mesh_dir.string().c_str());

  // Golden comparison: the delivered scene must be state-identical to the
  // same scene loaded from a local file.
  if (!reference_pkx.empty()) {
    std::vector<std::uint8_t> reference;
    if (!read_all(reference_pkx, reference)) {
      std::printf("POKO_SCENE_DELIVERY_FAIL error=reference_unreadable\n");
      return 1;
    }
    const bool bytes_match = reference == delivered.pkx_bytes;
    poko::shell::SceneStartupSession file_session;
    if (!file_session.start_from_file(reference_pkx.c_str(), &status)) {
      std::printf("POKO_SCENE_DELIVERY_FAIL error=reference_load_failed status=%d\n",
                  static_cast<int>(status.code));
      return 1;
    }
    bool state_match = bytes_match && file_session.entity_count() == session.entity_count();
    for (std::size_t i = 0; state_match && i < session.entity_count(); ++i) {
      PokoSceneEntity delivered_entity{};
      PokoSceneEntity file_entity{};
      state_match = session.read_entity(i, &delivered_entity) &&
                    file_session.read_entity(i, &file_entity) &&
                    delivered_entity.id == file_entity.id &&
                    delivered_entity.parent == file_entity.parent &&
                    delivered_entity.mesh_slot == file_entity.mesh_slot &&
                    delivered_entity.mesh_generation == file_entity.mesh_generation;
    }
    std::printf("POKO_SCENE_DELIVERY_STATE bytes_match=%d state_match=%d\n",
                bytes_match ? 1 : 0, state_match ? 1 : 0);
    return (bytes_match && state_match) ? 0 : 1;
  }
  return 0;
}
