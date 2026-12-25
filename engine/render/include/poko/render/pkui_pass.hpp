#pragma once

#include "poko/render/framegraph/frame_graph.hpp"
#include "poko/resource/sdf_font.hpp"
#include "poko/studio/ui_a11y.hpp"
#include "poko/studio/ui_binary.hpp"
#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_focus.hpp"
#include "poko/studio/ui_layout.hpp"
#include "poko/studio/ui_theme.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::render {

// GPU-ready vertex for the PKUI retained-mode UI pass (`pkui.vert`/`pkui.frag`).
struct PkuiVertex {
  float x = 0.0f;
  float y = 0.0f;
  float u = 0.0f;
  float v = 0.0f;
  std::uint32_t rgba = 0xFFFFFFFFu;  // packed R8G8B8A8 (R in low byte)
  std::uint32_t mode = 0;            // 0 = solid/bevel, 1 = MSDF glyph, 2 = texture
};

struct PkuiScissor {
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::uint32_t w = 0;
  std::uint32_t h = 0;
};

struct PkuiDrawBatch {
  std::uint32_t index_offset = 0;
  std::uint32_t index_count = 0;
  std::uint32_t texture_id = 0;  // 0 = solid/default font atlas page 0
  PkuiScissor scissor{};
};

struct PkuiFrameMesh {
  std::vector<PkuiVertex> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<PkuiDrawBatch> batches;
  double viewport_w = 0.0;
  double viewport_h = 0.0;
};

struct PkuiEventOutput {
  std::string node_id;
  std::string handler;
  bool activated = false;
};

struct PkuiResolvedPalette {
  studio::Rgba window{236, 233, 216, 255};
  studio::Rgba panel{246, 243, 234, 255};
  studio::Rgba text{18, 18, 20, 255};
  studio::Rgba text_disabled{154, 151, 140, 255};
  studio::Rgba bevel_light{255, 255, 255, 255};
  studio::Rgba bevel_dark{128, 128, 120, 255};
  studio::Rgba accent{49, 106, 197, 255};
  studio::Rgba accent_text{255, 255, 255, 255};
  studio::Rgba focus{49, 106, 197, 255};
};

// Retained-mode PKUI compositor pass: loads compiled PKUI binary blobs,
// solves constraint layout, routes pointer/gamepad focus & events, and
// tessellates quads + MSDF text into GPU-ready batches + FrameGraph pass.
class PkuiPass {
 public:
  PkuiPass();

  // Loads a compiled PKUI binary blob (zero JSON parsing).
  // Fail-closed: on error, leaves the previous document untouched.
  [[nodiscard]] bool load_pkui(std::span<const std::uint8_t> blob,
                               std::string* error = nullptr);

  // Sets the active skin ("classic", "flat", or custom Theme).
  [[nodiscard]] bool set_theme_by_id(std::string_view id);
  void set_theme(const studio::Theme& theme);

  // Registers AST-05 PokoFont glyph slots for MSDF text tessellation.
  void set_font_glyphs(std::span<const resource::GlyphSlot> glyphs,
                       std::uint32_t atlas_size = resource::kSdfAtlasSize);

  // Updates viewport dimensions and re-solves layout if changed.
  [[nodiscard]] bool set_viewport(double width, double height);

  // Input routing (pointer & gamepad/keyboard focus ring).
  void pointer_move(double x, double y);
  [[nodiscard]] PkuiEventOutput pointer_click(double x, double y);
  [[nodiscard]] PkuiEventOutput step_pad(const studio::PadState& pad);
  [[nodiscard]] std::string_view focused_id() const { return focus_.focused_id(); }
  [[nodiscard]] std::string_view hovered_id() const { return hovered_id_; }

  // Tessellates the laid-out tree into vertex/index/batch buffers.
  [[nodiscard]] bool build_frame(PkuiFrameMesh& out) const;

  // Registers the PKUI overlay pass into `graph` reading `backbuffer_in` and
  // writing `backbuffer_out`.
  [[nodiscard]] FrameGraphError register_frame_graph_pass(
      FrameGraph& graph,
      std::string backbuffer_in,
      std::string backbuffer_out,
      std::function<void()> on_execute = {}) const;

  [[nodiscard]] bool has_document() const { return root_.has_value(); }
  [[nodiscard]] std::uint64_t document_hash() const { return doc_hash_; }
  [[nodiscard]] const studio::LayoutResult& layout() const { return layout_; }
  [[nodiscard]] const PkuiResolvedPalette& palette() const { return palette_; }

 private:
  void resolve_palette(const studio::Theme& theme);
  void rebuild_layout_and_a11y();
  [[nodiscard]] const studio::Node* find_hit_node(double x, double y) const;
  [[nodiscard]] std::string find_activate_handler(const studio::Node& node) const;

  std::optional<studio::Node> root_;
  std::uint64_t doc_hash_ = 0;
  studio::LayoutResult layout_;
  studio::A11yTree a11y_;
  studio::FocusRing focus_;
  PkuiResolvedPalette palette_;
  double viewport_w_ = 1280.0;
  double viewport_h_ = 720.0;
  std::string hovered_id_;
  std::unordered_map<char32_t, resource::GlyphSlot> glyphs_;
  std::uint32_t atlas_size_ = resource::kSdfAtlasSize;
};

}  // namespace poko::render
