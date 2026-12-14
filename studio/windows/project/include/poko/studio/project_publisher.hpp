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

struct PublishReceipt {
  bool ok = false;
  std::string word;
  std::string word_key;
  std::uint64_t position = 0;
  std::string error;
};

// Packages a Studio scene + compiled PKUI into a deterministic `.pkx` bundle
// and publishes it to the PokoX Control Plane (`PUT /v1/chunks/:cid` + `POST /v1/publish`).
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
};

}  // namespace poko::studio
