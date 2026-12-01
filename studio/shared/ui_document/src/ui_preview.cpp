#include "poko/studio/ui_preview.hpp"

namespace poko::studio {

const std::vector<DevicePreset>& device_presets() {
  static const std::vector<DevicePreset> presets{
      DevicePreset{"android_phone", 360.0, 800.0, 3.0},
      DevicePreset{"hd_720p", 1280.0, 720.0, 1.0},
  };
  return presets;
}

const DevicePreset* find_preset(std::string_view name) {
  for (const DevicePreset& preset : device_presets())
    if (preset.name == name) return &preset;
  return nullptr;
}

const PreviewNode* PreviewFrame::node(std::string_view id) const {
  for (const PreviewNode& entry : nodes)
    if (entry.id == id) return &entry;
  return nullptr;
}

PreviewFrame render_preview(const Node& root, const DevicePreset& preset) {
  PreviewFrame frame;
  frame.preset = preset;
  frame.pixel_width = preset.pixel_width();
  frame.pixel_height = preset.pixel_height();

  LayoutResult layout = solve_layout(root, LayoutRect{0.0, 0.0, preset.width, preset.height});
  if (!layout.ok()) {
    frame.error = layout.error;
    return frame;
  }

  frame.nodes.reserve(layout.nodes.size());
  for (const LayoutEntry& entry : layout.nodes) {
    const Node& node = *entry.node;
    frame.nodes.push_back(PreviewNode{node.id, node.type, entry.bounds, node.text, node.visible});
  }
  return frame;
}

}  // namespace poko::studio
