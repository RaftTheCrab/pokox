#pragma once

#include "poko/client/chunk_cache.hpp"
#include "poko/client/control/http_control_client.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace poko::shell {

// D3 (OD-4 P5): the client-side half of the publish path. On Join the client
// fetches the game's release record (manifest route), downloads every chunk
// the record names — the `.pkx` bundle and each mesh key's PMES bytes —
// verifies sha256 per chunk against its CID, pins the verified chunks into
// the patcher cache (keyed by CID, so re-joins skip the network), stages the
// verified PMES under `mesh_dir/<mesh key>.pmes` for the renderer, and hands
// the verified `.pkx` bytes to SceneStartupSession::start_from_bytes.
//
// The host is unchanged: sessions are what the host serves; scenes render
// client-side from verified content. Every failure is a mapped error; the
// word used to fetch is the word the player browsed.

enum class SceneDeliveryError : std::uint8_t {
  none,               // fetched, verified, staged
  invalid_argument,   // empty word or an unset control client
  manifest_not_found, // the game, its live release, or its record is gone (404)
  invalid_manifest,   // the release record is malformed (bad CID, bad mapping,
                      // missing or non-hex word_key / developer_sig)
  bad_signature,      // the record's developer_sig fails Ed25519 verification
                      // against the committed release trust anchor
  chunk_not_found,    // a chunk the record names is not in the store (404)
  chunk_corrupt,      // fetched bytes failed their SHA-256 check
  http_error,         // transport failure or unexpected status
  io_error,           // the cache directory could not be written
};

[[nodiscard]] const char* scene_delivery_error_name(SceneDeliveryError error);

struct DeliveredScene {
  // Hash-verified `.pkx` bytes — feed them to start_from_bytes.
  std::vector<std::uint8_t> pkx_bytes;
  // Directory holding the verified PMES files as `<mesh key>.pmes`; pass it
  // to the renderer as the mesh dir so mesh resolution comes from the
  // manifest mapping, not from local fixture keys.
  std::filesystem::path mesh_dir;
  std::string manifest_cid;  // the release record's bundle CID (64 hex)
};

class SceneDelivery {
 public:
  // `control` fetches the release record and chunk bytes; `cache` is the
  // patcher cache the verified chunks are pinned into; `cache_dir` is the
  // on-disk verified chunk store (re-joins read from it instead of the
  // network, still hash-verifying).
  //
  // D4: the record's `developer_sig` is verified against the release trust
  // anchor BEFORE any chunk is fetched or written. `release_pubkey` injects
  // a test anchor (32 raw Ed25519 bytes); null — the default — uses the
  // production anchor committed in third_party/ed25519/poko_release_anchor.h.
  SceneDelivery(const poko::client::control::HttpControlClient& control,
                poko::client::ChunkCache& cache,
                std::filesystem::path cache_dir,
                const std::uint8_t* release_pubkey = nullptr);

  [[nodiscard]] SceneDeliveryError fetch_and_verify(std::string_view word,
                                                    DeliveredScene& out);

 private:
  // Downloads (or reads from the on-disk cache) the chunk named `cid`,
  // verifies sha256(bytes) == cid, pins it into the patcher cache, and
  // returns the verified bytes. Mapped errors on any failure.
  [[nodiscard]] SceneDeliveryError verified_chunk(const std::string& cid,
                                                  std::vector<std::uint8_t>& out);

  const poko::client::control::HttpControlClient* control_;
  poko::client::ChunkCache* cache_;
  std::filesystem::path chunks_dir_;
  std::filesystem::path mesh_dir_;
  std::array<std::uint8_t, 32> release_pubkey_{};  // D4 trust anchor
};

}  // namespace poko::shell
