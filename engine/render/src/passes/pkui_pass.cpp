#include "poko/render/pkui_pass.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace poko::render {
namespace {

std::uint32_t pack_rgba(const studio::Rgba& c) noexcept {
  return std::uint32_t{c.r} | (std::uint32_t{c.g} << 8) |
         (std::uint32_t{c.b} << 16) | (std::uint32_t{c.a} << 24);
}

studio::Rgba resolve_color(const studio::Theme& theme,
                           std::string_view token_name,
                           studio::Rgba fallback) {
  const auto res = studio::resolve_token(theme, token_name);
  if (!res.ok()) return fallback;
  const auto parsed = studio::parse_hex_color(*res.value);
  return parsed.value_or(fallback);
}

void push_quad(PkuiFrameMesh& mesh,
               float x0, float y0, float x1, float y1,
               float u0, float v0, float u1, float v1,
               std::uint32_t rgba, std::uint32_t mode) {
  if (x1 <= x0 || y1 <= y0) return;
  const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
  mesh.vertices.push_back(PkuiVertex{x0, y0, u0, v0, rgba, mode});
  mesh.vertices.push_back(PkuiVertex{x1, y0, u1, v0, rgba, mode});
  mesh.vertices.push_back(PkuiVertex{x1, y1, u1, v1, rgba, mode});
  mesh.vertices.push_back(PkuiVertex{x0, y1, u0, v1, rgba, mode});
  mesh.indices.push_back(base + 0);
  mesh.indices.push_back(base + 1);
  mesh.indices.push_back(base + 2);
  mesh.indices.push_back(base + 0);
  mesh.indices.push_back(base + 2);
  mesh.indices.push_back(base + 3);
}

void push_bevel_border(PkuiFrameMesh& mesh,
                       float x, float y, float w, float h,
                       float thickness,
                       std::uint32_t tl_rgba,
                       std::uint32_t br_rgba) {
  if (w <= 2.0f * thickness || h <= 2.0f * thickness) return;
  // Top & Left
  push_quad(mesh, x, y, x + w, y + thickness, 0, 0, 0, 0, tl_rgba, 0);
  push_quad(mesh, x, y, x + thickness, y + h, 0, 0, 0, 0, tl_rgba, 0);
  // Bottom & Right
  push_quad(mesh, x, y + h - thickness, x + w, y + h, 0, 0, 0, 0, br_rgba, 0);
  push_quad(mesh, x + w - thickness, y, x + w, y + h, 0, 0, 0, 0, br_rgba, 0);
}

bool contains_point(const studio::LayoutRect& r, double x, double y) noexcept {
  return x >= r.x && x <= (r.x + r.w) && y >= r.y && y <= (r.y + r.h);
}

bool is_interactive_type(studio::NodeType t) noexcept {
  switch (t) {
    case studio::NodeType::BevelButton:
    case studio::NodeType::GlossInput:
    case studio::NodeType::Checkbox:
    case studio::NodeType::Radio:
    case studio::NodeType::ComboBox:
    case studio::NodeType::Slider:
    case studio::NodeType::TabStrip:
    case studio::NodeType::ListView:
    case studio::NodeType::InventoryGrid:
    case studio::NodeType::MenuBar:
    case studio::NodeType::Carousel:
      return true;
    default:
      return false;
  }
}

std::vector<char32_t> decode_utf8_lossy(std::string_view s) {
  std::vector<char32_t> out;
  std::size_t i = 0;
  while (i < s.size()) {
    const auto b0 = static_cast<std::uint8_t>(s[i]);
    if (b0 < 0x80) {
      out.push_back(static_cast<char32_t>(b0));
      ++i;
    } else if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
      const char32_t cp = ((b0 & 0x1Fu) << 6) | (static_cast<std::uint8_t>(s[i + 1]) & 0x3Fu);
      out.push_back(cp);
      i += 2;
    } else if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
      const char32_t cp = ((b0 & 0x0Fu) << 12) |
                          ((static_cast<std::uint8_t>(s[i + 1]) & 0x3Fu) << 6) |
                          (static_cast<std::uint8_t>(s[i + 2]) & 0x3Fu);
      out.push_back(cp);
      i += 3;
    } else if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
      const char32_t cp = ((b0 & 0x07u) << 18) |
                          ((static_cast<std::uint8_t>(s[i + 1]) & 0x3Fu) << 12) |
                          ((static_cast<std::uint8_t>(s[i + 2]) & 0x3Fu) << 6) |
                          (static_cast<std::uint8_t>(s[i + 3]) & 0x3Fu);
      out.push_back(cp);
      i += 4;
    } else {
      out.push_back(resource::kTofuCodepoint);
      ++i;
    }
  }
  return out;
}

}  // namespace

PkuiPass::PkuiPass() {
  resolve_palette(studio::classic_theme());
}

void PkuiPass::resolve_palette(const studio::Theme& theme) {
  palette_.window = resolve_color(theme, "color.window", palette_.window);
  palette_.panel = resolve_color(theme, "color.panel", palette_.panel);
  palette_.text = resolve_color(theme, "color.text", palette_.text);
  palette_.text_disabled = resolve_color(theme, "color.text.disabled", palette_.text_disabled);
  palette_.bevel_light = resolve_color(theme, "color.bevel.light", palette_.bevel_light);
  palette_.bevel_dark = resolve_color(theme, "color.bevel.dark", palette_.bevel_dark);
  palette_.accent = resolve_color(theme, "color.accent", palette_.accent);
  palette_.accent_text = resolve_color(theme, "color.accent.text", palette_.accent_text);
  palette_.focus = resolve_color(theme, "color.focus", palette_.accent);
}

bool PkuiPass::set_theme_by_id(std::string_view id) {
  const studio::Theme* t = studio::theme_by_id(id);
  if (!t) return false;
  resolve_palette(*t);
  return true;
}

void PkuiPass::set_theme(const studio::Theme& theme) {
  resolve_palette(theme);
}

void PkuiPass::set_font_glyphs(std::span<const resource::GlyphSlot> glyphs,
                               std::uint32_t atlas_size) {
  glyphs_.clear();
  atlas_size_ = atlas_size > 0 ? atlas_size : resource::kSdfAtlasSize;
  for (const auto& g : glyphs) {
    glyphs_[g.codepoint] = g;
  }
}

void PkuiPass::rebuild_layout_and_a11y() {
  if (!root_.has_value()) {
    layout_ = {};
    a11y_ = {};
    focus_ = {};
    return;
  }
  const studio::LayoutRect vp{0.0, 0.0, viewport_w_, viewport_h_};
  layout_ = studio::solve_layout(*root_, vp);
  a11y_ = studio::build_a11y_tree(*root_, vp);
  focus_ = studio::FocusRing(a11y_);
}

bool PkuiPass::load_pkui(std::span<const std::uint8_t> blob, std::string* error) {
  if (error) error->clear();
  const auto res = studio::load_document(blob);
  if (!res.ok()) {
    if (error && res.error.has_value()) {
      *error = res.error->code + ": " + res.error->message;
    }
    return false;
  }
  const studio::LayoutRect vp{0.0, 0.0, viewport_w_, viewport_h_};
  auto next_layout = studio::solve_layout(*res.root, vp);
  if (!next_layout.ok()) {
    if (error && next_layout.error.has_value()) {
      *error = next_layout.error->path + ": " + next_layout.error->detail;
    }
    return false;
  }

  root_ = std::move(res.root);
  doc_hash_ = res.hash;
  if (!root_->style.theme.empty()) {
    (void)set_theme_by_id(root_->style.theme);
  }
  layout_ = studio::solve_layout(*root_, vp);
  a11y_ = studio::build_a11y_tree(*root_, vp);
  focus_ = studio::FocusRing(a11y_);
  hovered_id_.clear();
  return true;
}

bool PkuiPass::set_viewport(double width, double height) {
  if (width <= 0.0 || height <= 0.0) return false;
  if (width == viewport_w_ && height == viewport_h_) return true;
  viewport_w_ = width;
  viewport_h_ = height;
  rebuild_layout_and_a11y();
  return layout_.ok();
}

const studio::Node* PkuiPass::find_hit_node(double x, double y) const {
  // Pre-order reverse scan hits the topmost leaf/widget first.
  for (auto it = layout_.nodes.rbegin(); it != layout_.nodes.rend(); ++it) {
    if (!it->node) continue;
    if (!contains_point(it->bounds, x, y)) continue;
    if (is_interactive_type(it->node->type) || !it->node->events.empty()) {
      return it->node;
    }
  }
  return nullptr;
}

std::string PkuiPass::find_activate_handler(const studio::Node& node) const {
  for (const auto& ev : node.events) {
    if (ev.event == "onClick" || ev.event == "onActivate" || !ev.handler.empty()) {
      return ev.handler;
    }
  }
  return {};
}

void PkuiPass::pointer_move(double x, double y) {
  const studio::Node* hit = find_hit_node(x, y);
  hovered_id_ = hit ? hit->id : std::string{};
}

PkuiEventOutput PkuiPass::pointer_click(double x, double y) {
  PkuiEventOutput out;
  const studio::Node* hit = find_hit_node(x, y);
  if (!hit) return out;
  hovered_id_ = hit->id;
  (void)focus_.set_focus(hit->id);
  out.node_id = hit->id;
  out.handler = find_activate_handler(*hit);
  out.activated = true;
  return out;
}

PkuiEventOutput PkuiPass::step_pad(const studio::PadState& pad) {
  PkuiEventOutput out;
  const studio::PadEvent ev = focus_.step(pad);
  if (ev.activated_id.empty()) return out;
  out.node_id = ev.activated_id;
  out.activated = true;
  for (const auto& entry : layout_.nodes) {
    if (entry.node && entry.node->id == ev.activated_id) {
      out.handler = find_activate_handler(*entry.node);
      break;
    }
  }
  return out;
}

bool PkuiPass::build_frame(PkuiFrameMesh& out) const {
  out.vertices.clear();
  out.indices.clear();
  out.batches.clear();
  out.viewport_w = viewport_w_;
  out.viewport_h = viewport_h_;

  if (!root_.has_value() || !layout_.ok()) return false;

  const std::uint32_t c_window = pack_rgba(palette_.window);
  const std::uint32_t c_panel = pack_rgba(palette_.panel);
  const std::uint32_t c_text = pack_rgba(palette_.text);
  const std::uint32_t c_bevel_l = pack_rgba(palette_.bevel_light);
  const std::uint32_t c_bevel_d = pack_rgba(palette_.bevel_dark);
  const std::uint32_t c_accent = pack_rgba(palette_.accent);
  const std::uint32_t c_accent_text = pack_rgba(palette_.accent_text);
  const std::uint32_t c_focus = pack_rgba(palette_.focus);

  const std::string_view focused = focus_.focused_id();

  for (std::size_t i = 0; i < layout_.nodes.size(); ++i) {
    const auto& entry = layout_.nodes[i];
    if (!entry.node) continue;
    const auto& node = *entry.node;
    const float x = static_cast<float>(entry.bounds.x);
    const float y = static_cast<float>(entry.bounds.y);
    const float w = static_cast<float>(entry.bounds.w);
    const float h = static_cast<float>(entry.bounds.h);
    if (w <= 0.0f || h <= 0.0f) continue;

    const bool is_root = (i == 0);
    const bool is_focused = (!focused.empty() && node.id == focused);
    const bool is_hovered = (!hovered_id_.empty() && node.id == hovered_id_);

    // Background & bevel per node type.
    if (node.type == studio::NodeType::Panel || node.type == studio::NodeType::Dialog ||
        node.type == studio::NodeType::WindowFrame || node.type == studio::NodeType::TabStrip) {
      push_quad(out, x, y, x + w, y + h, 0, 0, 0, 0, is_root ? c_window : c_panel, 0);
      if (node.style.bevel || node.type == studio::NodeType::Dialog) {
        push_bevel_border(out, x, y, w, h, 1.0f, c_bevel_l, c_bevel_d);
      }
    } else if (node.type == studio::NodeType::BevelButton ||
               node.type == studio::NodeType::TitleBar) {
      const std::uint32_t bg = (is_hovered || node.type == studio::NodeType::TitleBar)
                                   ? c_accent
                                   : c_panel;
      push_quad(out, x, y, x + w, y + h, 0, 0, 0, 0, bg, 0);
      push_bevel_border(out, x, y, w, h, 1.0f, c_bevel_l, c_bevel_d);
    } else if (node.type == studio::NodeType::ProgressBar) {
      push_quad(out, x, y, x + w, y + h, 0, 0, 0, 0, c_panel, 0);
      push_bevel_border(out, x, y, w, h, 1.0f, c_bevel_d, c_bevel_l);
      push_quad(out, x + 2.0f, y + 2.0f, x + std::max(2.0f, w * 0.5f), y + h - 2.0f,
                0, 0, 0, 0, c_accent, 0);
    } else if (node.type == studio::NodeType::GlossInput ||
               node.type == studio::NodeType::Checkbox) {
      push_quad(out, x, y, x + w, y + h, 0, 0, 0, 0, c_panel, 0);
      push_bevel_border(out, x, y, w, h, 1.0f, c_bevel_d, c_bevel_l);
    }

    if (is_focused) {
      push_bevel_border(out, x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, 1.0f, c_focus, c_focus);
    }

    // MSDF text glyphs when text is present.
    if (!node.text.empty()) {
      const std::uint32_t text_rgba =
          (is_hovered && node.type == studio::NodeType::BevelButton) ||
                  node.type == studio::NodeType::TitleBar
              ? c_accent_text
              : c_text;
      const float font_px = 14.0f;
      float pen_x = x + 6.0f;
      const float pen_y = y + (h - font_px) * 0.5f;
      const float inv_atlas = 1.0f / static_cast<float>(atlas_size_);

      for (char32_t cp : decode_utf8_lossy(node.text)) {
        auto it = glyphs_.find(cp);
        if (it == glyphs_.end()) {
          it = glyphs_.find(resource::kTofuCodepoint);
        }
        if (it != glyphs_.end()) {
          const auto& g = it->second;
          const float u0 = static_cast<float>(g.x) * inv_atlas;
          const float v0 = static_cast<float>(g.y) * inv_atlas;
          const float u1 = static_cast<float>(g.x + g.width) * inv_atlas;
          const float v1 = static_cast<float>(g.y + g.height) * inv_atlas;
          push_quad(out, pen_x, pen_y, pen_x + font_px, pen_y + font_px,
                    u0, v0, u1, v1, text_rgba, 1u);
          pen_x += std::max(4.0f, (static_cast<float>(g.advance_64) / 64.0f) * font_px);
        } else {
          // Fallback advance when no font atlas is bound yet.
          pen_x += font_px * 0.55f;
        }
      }
    }
  }

  if (!out.indices.empty()) {
    PkuiDrawBatch batch;
    batch.index_offset = 0;
    batch.index_count = static_cast<std::uint32_t>(out.indices.size());
    batch.texture_id = 0;
    batch.scissor = PkuiScissor{
        0, 0,
        static_cast<std::uint32_t>(std::max(1.0, std::floor(viewport_w_))),
        static_cast<std::uint32_t>(std::max(1.0, std::floor(viewport_h_))),
    };
    out.batches.push_back(batch);
  }
  return true;
}

FrameGraphError PkuiPass::register_frame_graph_pass(
    FrameGraph& graph,
    std::string backbuffer_in,
    std::string backbuffer_out,
    std::function<void()> on_execute) const {
  FramePass pass;
  pass.name = "pkui_overlay";
  pass.reads = {std::move(backbuffer_in)};
  pass.writes = {std::move(backbuffer_out)};
  pass.execute = std::move(on_execute);
  return graph.add_pass(std::move(pass));
}

}  // namespace poko::render
