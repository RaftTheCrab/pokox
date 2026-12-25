#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-07: live preview and device presets. The preview lays a document out at
// the exact size a target device gives it, so the maker sees what will ship
// instead of the design frame. Everything here is headless and deterministic:
// the shell paints the frame it gets back.

struct DevicePreset {
  std::string name;
  double width = 0.0;   // dp (layout points)
  double height = 0.0;  // dp
  double scale = 1.0;   // raster pixels per dp

  [[nodiscard]] double pixel_width() const { return width * scale; }
  [[nodiscard]] double pixel_height() const { return height * scale; }

  [[nodiscard]] bool operator==(const DevicePreset&) const = default;
};

// The presets the maker offers: a portrait Android phone (360x800 dp at 3x)
// and a 1280x720 landscape target at 1x.
[[nodiscard]] const std::vector<DevicePreset>& device_presets();
[[nodiscard]] const DevicePreset* find_preset(std::string_view name);

struct PreviewNode {
  std::string id;
  NodeType type = NodeType::Panel;
  LayoutRect bounds{};
  std::string text;
  std::string visible;  // visibility expression, evaluated against @state by the shell

  [[nodiscard]] bool operator==(const PreviewNode&) const = default;
};

struct PreviewFrame {
  DevicePreset preset;
  double pixel_width = 0.0;
  double pixel_height = 0.0;
  std::vector<PreviewNode> nodes;  // pre-order, root first
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
  [[nodiscard]] const PreviewNode* node(std::string_view id) const;
};

// Lays the document out at the preset's viewport. A frame that reports an error
// carries no nodes.
[[nodiscard]] PreviewFrame render_preview(const Node& root, const DevicePreset& preset);

}  // namespace poko::studio
