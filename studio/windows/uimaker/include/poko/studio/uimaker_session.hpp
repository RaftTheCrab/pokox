#pragma once

#include "poko/studio/ui_binary.hpp"
#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_hot_reload.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// Studio UIMaker authoring session: parses `.ui.json`, validates layout and
// applies hot-reload patches (preserving `@state` across edits), and emits
// compiled `PKUI` binary blobs for packaging into `.pkx`.
class UiMakerSession {
 public:
  UiMakerSession() = default;

  [[nodiscard]] bool apply_ui_json(
      std::string_view ui_json,
      std::vector<StateEntry> state_updates = {},
      LayoutRect viewport = HotReloadSession::kDefaultViewport,
      std::string* error = nullptr);

  [[nodiscard]] bool has_document() const noexcept { return !pkui_.bytes.empty(); }
  [[nodiscard]] std::uint32_t revision() const noexcept { return hot_reload_.revision(); }
  [[nodiscard]] std::string_view state_value(std::string_view name) const {
    return hot_reload_.state_value(name);
  }
  [[nodiscard]] std::span<const std::uint8_t> pkui_bytes() const noexcept {
    return pkui_.bytes;
  }
  [[nodiscard]] std::uint64_t pkui_hash() const noexcept { return pkui_.hash; }

 private:
  HotReloadSession hot_reload_;
  BinaryDocument pkui_;
};

}  // namespace poko::studio
