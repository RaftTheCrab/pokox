#pragma once

#include "poko/studio/scene_editor.hpp"
#include "poko/studio/uimaker_session.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

struct StudioBundle {
  std::vector<std::uint8_t> pkx_bytes;
  std::string pkb_schema_text;
  std::vector<std::uint8_t> pkui_bytes;
  std::string pkx_cid;   // 64 lowercase hex SHA-256
  std::string pkb_hash;  // 64 lowercase hex SHA-256
  bool ok = false;
  std::string error;
};

// D3 (OD-4 P5): one asset the publish ships with the scene — the PMES bytes
// for a mesh key the `.pkx` references.
struct PublishAsset {
  std::string key;  // mesh asset key, as the scene references it
  std::vector<std::uint8_t> pmes_bytes;
};

struct PublishOptions {
  // The operator's ticket secret, from operator config (never a flag
  // default). The service token is derived from it, matching the control
  // plane's derivation.
  std::string ticket_secret;
  std::vector<PublishAsset> assets;
  // D4 (OD-5): 32 raw Ed25519 bytes of the release trust anchor. Empty —
  // the default — uses the production anchor committed in
  // third_party/ed25519/poko_release_anchor.h; tests inject their own.
  std::vector<std::uint8_t> release_pubkey;
};

struct PublishReceipt {
  bool ok = false;
  std::string word;
  std::string word_key;
  std::uint64_t position = 0;
  std::string error;
};

// Packages a Studio scene + compiled PKUI into a deterministic `.pkx` bundle
// and publishes it to the PokoX Control Plane (`PUT /v1/chunks/:cid` +
// `POST /v1/publish`). D3: the publish carries the asset manifest (mesh key
// -> CID) and the `x-pokox-service-token` header (missing before D3 — every
// publish 401'd), and the receipt's release-record signature is verified
// over word_key + manifest_cid before the receipt is trusted.
class ProjectPublisher {
 public:
  [[nodiscard]] static StudioBundle build_bundle(const SceneEditor& scene,
                                                 const UiMakerSession& ui,
                                                 std::uint64_t pkb_seed = 1);

  [[nodiscard]] static PublishReceipt publish_to_control_plane(
      std::string_view control_host,
      std::uint16_t control_port,
      std::string_view game_id,
      std::string_view developer_id,
      std::string_view word,
      const StudioBundle& bundle);

  // D3: the full publish — assets first, then the bundle, then the registry
  // row with its asset manifest; fails closed when the receipt signature
  // does not verify. `options.ticket_secret` must be non-empty.
  [[nodiscard]] static PublishReceipt publish_bundle(
      std::string_view control_host,
      std::uint16_t control_port,
      std::string_view game_id,
      std::string_view developer_id,
      std::string_view word,
      const StudioBundle& bundle,
      const PublishOptions& options);
};

}  // namespace poko::studio
