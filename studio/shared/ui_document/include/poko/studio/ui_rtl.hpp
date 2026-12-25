#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"
#include "poko/studio/ui_preview.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace poko::studio {

// LOC-04: right-to-left layout mode. The solver and preview always produce a
// left-to-right frame; an RTL locale reflects that frame horizontally inside
// the same dp viewport. Ids, pre-order, sizes and text are untouched (text
// shaping belongs to the text stack), and a node that fit the viewport still
// fits after the reflection.

enum class LayoutDirection : std::uint8_t { Ltr, Rtl };

// True for the primary language subtags ar, he, fa and ur, with an optional
// `-` or `_` region suffix (`ar-EG`, `he_IL`). The tag is compared
// case-insensitively.
[[nodiscard]] bool is_rtl_locale(std::string_view locale);

// Anchor mapping for callers that mirror a document before solving it:
// TopLeft<->TopRight, Left<->Right, BottomLeft<->BottomRight; Top, Center,
// Bottom and Stretch are unchanged.
[[nodiscard]] Anchor mirror_anchor(Anchor anchor);

// A solved preview reflected into RTL. `viewport` is the preset's dp box;
// `preset` and the pixel size ride along so the renderer rasterises at the same
// scale it would have used for the unmirrored frame.
struct MirroredFrame {
  DevicePreset preset;
  LayoutRect viewport{};
  double pixel_width = 0.0;
  double pixel_height = 0.0;
  std::vector<PreviewNode> nodes;  // pre-order, ids and text untouched
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
  [[nodiscard]] const PreviewNode* node(std::string_view id) const;
};

// Reflects every solved box: x' = viewport.width - (x + w), y, w and h are
// unchanged. Mirroring the solved boxes is used instead of flipping anchors
// before layout because a reflection is an exact copy of the boxes the LTR
// solve already validated, while flipping anchors first would re-resolve
// percent and fill sizes against asymmetric padding and could move or clip
// nodes. A frame that already carries an error stays an error with no nodes.
[[nodiscard]] MirroredFrame mirror_frame(const PreviewFrame& frame);

// Solves `root` at the preset's dp viewport and mirrors it for Rtl; Ltr
// returns the solved frame unchanged.
[[nodiscard]] MirroredFrame mirror_document(const Node& root, const DevicePreset& preset,
                                            LayoutDirection direction);

}  // namespace poko::studio
