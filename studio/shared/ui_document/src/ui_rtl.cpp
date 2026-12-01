#include "poko/studio/ui_rtl.hpp"

#include <cctype>
#include <cstddef>
#include <string_view>

namespace poko::studio {
namespace {

constexpr std::string_view kRtlLanguages[] = {"ar", "he", "fa", "ur"};

bool is_rtl_language(std::string_view tag) {
  for (std::string_view language : kRtlLanguages) {
    if (tag.size() != language.size()) continue;
    bool same = true;
    for (std::size_t i = 0; i < tag.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(tag[i])) != language[i]) {
        same = false;
        break;
      }
    }
    if (same) return true;
  }
  return false;
}

}  // namespace

bool is_rtl_locale(std::string_view locale) {
  std::size_t end = 0;
  while (end < locale.size() && locale[end] != '-' && locale[end] != '_') ++end;
  return is_rtl_language(locale.substr(0, end));
}

Anchor mirror_anchor(Anchor anchor) {
  switch (anchor) {
    case Anchor::TopLeft: return Anchor::TopRight;
    case Anchor::TopRight: return Anchor::TopLeft;
    case Anchor::Left: return Anchor::Right;
    case Anchor::Right: return Anchor::Left;
    case Anchor::BottomLeft: return Anchor::BottomRight;
    case Anchor::BottomRight: return Anchor::BottomLeft;
    case Anchor::Top:
    case Anchor::Center:
    case Anchor::Bottom:
    case Anchor::Stretch:
      return anchor;
  }
  return anchor;
}

const PreviewNode* MirroredFrame::node(std::string_view id) const {
  for (const PreviewNode& entry : nodes)
    if (entry.id == id) return &entry;
  return nullptr;
}

MirroredFrame mirror_frame(const PreviewFrame& frame) {
  MirroredFrame mirrored;
  mirrored.preset = frame.preset;
  mirrored.viewport =
      LayoutRect{0.0, 0.0, frame.preset.width, frame.preset.height};
  mirrored.pixel_width = frame.pixel_width;
  mirrored.pixel_height = frame.pixel_height;
  if (!frame.ok()) {
    mirrored.error = frame.error;
    return mirrored;
  }

  mirrored.nodes.reserve(frame.nodes.size());
  for (const PreviewNode& node : frame.nodes) {
    PreviewNode copy = node;
    copy.bounds.x = mirrored.viewport.w - (node.bounds.x + node.bounds.w);
    mirrored.nodes.push_back(copy);
  }
  return mirrored;
}

MirroredFrame mirror_document(const Node& root, const DevicePreset& preset,
                              LayoutDirection direction) {
  const PreviewFrame frame = render_preview(root, preset);
  if (direction == LayoutDirection::Rtl) return mirror_frame(frame);

  MirroredFrame unchanged;
  unchanged.preset = frame.preset;
  unchanged.viewport = LayoutRect{0.0, 0.0, preset.width, preset.height};
  unchanged.pixel_width = frame.pixel_width;
  unchanged.pixel_height = frame.pixel_height;
  unchanged.nodes = frame.nodes;
  unchanged.error = frame.error;
  return unchanged;
}

}  // namespace poko::studio
