#include "poko/render/sdl_ui_renderer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace poko::render {
namespace {

constexpr std::string_view kTokenScreen = "color.window";
constexpr std::string_view kTokenButtonText = "color.text";

using studio::Node;
using studio::NodeType;
using studio::Theme;

UiColor fallback_color(std::string_view token) {
  if (token == kTokenPanel || token == kTokenScreen || token == kTokenButton) return {23, 26, 35, 255};
  if (token == kTokenPanelEdge) return {42, 47, 61, 255};
  if (token == kTokenText || token == kTokenButtonText) return {230, 232, 238, 255};
  if (token == kTokenTextDim) return {154, 160, 180, 255};
  if (token == kTokenAccent) return {224, 74, 112, 255};
  if (token == kTokenAccentText) return {255, 255, 255, 255};
  if (token == kTokenButtonHover) return {48, 54, 74, 255};
  if (token == kTokenButtonEdge) return {58, 64, 84, 255};
  if (token == kTokenTrack) return {38, 43, 56, 255};
  if (token == kTokenOk) return {78, 203, 141, 255};
  if (token == kTokenDanger) return {224, 82, 82, 255};
  if (token == kTokenGold) return {240, 206, 92, 255};
  return {255, 255, 255, 255};
}

UiColor resolve_color(const Theme& theme, std::string_view token) {
  const studio::ResolveResult resolved = studio::resolve_token(theme, token);
  if (resolved.ok()) {
    if (const auto rgba = studio::parse_hex_color(*resolved.value)) {
      return {rgba->r, rgba->g, rgba->b, rgba->a};
    }
  }
  return fallback_color(token);
}

UiColor mix(UiColor base, UiColor other, float t) {
  const auto blend = [t](std::uint8_t a, std::uint8_t b) {
    return static_cast<std::uint8_t>(std::lround(static_cast<float>(a) * (1.0f - t) +
                                                 static_cast<float>(b) * t));
  };
  return {blend(base.r, other.r), blend(base.g, other.g), blend(base.b, other.b),
          blend(base.a, other.a)};
}

UiColor lighten(UiColor color, float amount) {
  return mix(color, {255, 255, 255, color.a}, amount);
}

UiColor darken(UiColor color, float amount) {
  return mix(color, {0, 0, 0, color.a}, amount);
}

bool uses_strong_face(const Node& node) {
  return node.font.find("SemiBold") != std::string::npos ||
         node.font.find("Bold") != std::string::npos;
}

float text_width(const FontAtlas& atlas, std::string_view text) {
  return atlas.measure(text);
}

// Draws one line, clipped by `max_x`; returns the pen position after the last
// laid-out glyph. The baseline sits from the caller, y grows down.
float draw_text(UiDrawList* out, const FontAtlas& atlas, std::string_view text, float x,
                float baseline, float max_x, UiColor color, bool strong) {
  float pen = x;
  std::size_t index = 0;
  while (index < text.size()) {
    const std::uint32_t codepoint = [&]() {
      const auto lead = static_cast<unsigned char>(text[index]);
      if (lead < 0x80) {
        ++index;
        return static_cast<std::uint32_t>(lead);
      }
      int extra = 0;
      std::uint32_t value = 0;
      if ((lead & 0xE0) == 0xC0) {
        extra = 1;
        value = lead & 0x1F;
      } else if ((lead & 0xF0) == 0xE0) {
        extra = 2;
        value = lead & 0x0F;
      } else if ((lead & 0xF8) == 0xF0) {
        extra = 3;
        value = lead & 0x07;
      } else {
        ++index;
        return 0xFFFDu;
      }
      if (index + static_cast<std::size_t>(extra) >= text.size()) {
        ++index;
        return 0xFFFDu;
      }
      for (int i = 1; i <= extra; ++i) {
        value = (value << 6) | (static_cast<unsigned char>(text[index + i]) & 0x3F);
      }
      index += static_cast<std::size_t>(extra) + 1;
      return value;
    }();
    const FontGlyph* glyph = atlas.find(codepoint);
    if (glyph == nullptr) continue;
    if (glyph->width > 0 && glyph->height > 0) {
      const float x0 = pen + static_cast<float>(glyph->offset_x);
      const float y0 = baseline + static_cast<float>(glyph->offset_y);
      const float x1 = x0 + static_cast<float>(glyph->width);
      const float y1 = y0 + static_cast<float>(glyph->height);
      if (x0 >= max_x) break;
      out->glyph(x0, y0, std::min(x1, max_x), y1, glyph->u0, glyph->v0, glyph->u1, glyph->v1,
                 color, strong);
    }
    pen += glyph->advance;
    if (pen >= max_x) break;
  }
  return pen;
}

float baseline_for(const FontAtlas& atlas, double box_y, double box_h) {
  const FontMetrics& metrics = atlas.metrics();
  const float line = metrics.ascent + metrics.descent;
  return static_cast<float>(box_y) + (static_cast<float>(box_h) - line) * 0.5f + metrics.ascent;
}

void draw_text_centered(UiDrawList* out, const FontAtlas& atlas, std::string_view text,
                        double box_x, double box_y, double box_w, double box_h, UiColor color,
                        bool strong) {
  const float width = text_width(atlas, text);
  const float x = static_cast<float>(box_x) + (static_cast<float>(box_w) - width) * 0.5f;
  draw_text(out, atlas, text, x, baseline_for(atlas, box_y, box_h),
            static_cast<float>(box_x + box_w), color, strong);
}

void draw_text_aligned(UiDrawList* out, const FontAtlas& atlas, std::string_view text,
                       double box_x, double box_y, double box_w, double box_h,
                       studio::Anchor anchor, UiColor color, bool strong) {
  const float width = text_width(atlas, text);
  float x = static_cast<float>(box_x);
  switch (anchor) {
    case studio::Anchor::Top:
    case studio::Anchor::Center:
    case studio::Anchor::Bottom:
      x += (static_cast<float>(box_w) - width) * 0.5f;
      break;
    case studio::Anchor::TopRight:
    case studio::Anchor::Right:
    case studio::Anchor::BottomRight:
      x += static_cast<float>(box_w) - width;
      break;
    default:
      break;
  }
  draw_text(out, atlas, text, x, baseline_for(atlas, box_y, box_h),
            static_cast<float>(box_x + box_w), color, strong);
}

void focus_ring(UiDrawList* out, double x, double y, double w, double h, UiColor color) {
  constexpr float kThickness = 2.0f;
  const auto fx = static_cast<float>(x);
  const auto fy = static_cast<float>(y);
  const auto fw = static_cast<float>(w);
  const auto fh = static_cast<float>(h);
  out->solid(fx - kThickness, fy - kThickness, fx + fw + kThickness, fy, color);
  out->solid(fx - kThickness, fy + fh, fx + fw + kThickness, fy + fh + kThickness, color);
  out->solid(fx - kThickness, fy, fx, fy + fh, color);
  out->solid(fx + fw, fy, fx + fw + kThickness, fy + fh, color);
}

}  // namespace

void UiDrawList::solid(float x0, float y0, float x1, float y1, UiColor color) {
  if (!(x1 > x0) || !(y1 > y0)) return;
  UiQuad quad;
  quad.x0 = x0;
  quad.y0 = y0;
  quad.x1 = x1;
  quad.y1 = y1;
  quad.color = color;
  quad.textured = false;
  quads.push_back(quad);
}

void UiDrawList::glyph(float x0, float y0, float x1, float y1, float u0, float v0, float u1,
                       float v1, UiColor color, bool strong) {
  if (!(x1 > x0) || !(y1 > y0)) return;
  UiQuad quad;
  quad.x0 = x0;
  quad.y0 = y0;
  quad.x1 = x1;
  quad.y1 = y1;
  quad.u0 = u0;
  quad.v0 = v0;
  quad.u1 = u1;
  quad.v1 = v1;
  quad.color = color;
  quad.textured = true;
  quad.strong = strong;
  quads.push_back(quad);
}

std::size_t UiDrawList::textured_quads() const {
  return static_cast<std::size_t>(std::count_if(
      quads.begin(), quads.end(), [](const UiQuad& quad) { return quad.textured; }));
}

std::size_t UiDrawList::solid_quads() const { return quads.size() - textured_quads(); }

std::uint64_t UiDrawList::mesh_hash() const {
  std::uint64_t hash = 1469598103934665603ull;
  const auto absorb = [&hash](const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) {
      hash ^= bytes[i];
      hash *= 1099511628211ull;
    }
  };
  for (const UiQuad& quad : quads) {
    absorb(&quad.x0, sizeof(float));
    absorb(&quad.y0, sizeof(float));
    absorb(&quad.x1, sizeof(float));
    absorb(&quad.y1, sizeof(float));
    absorb(&quad.u0, sizeof(float));
    absorb(&quad.v0, sizeof(float));
    absorb(&quad.u1, sizeof(float));
    absorb(&quad.v1, sizeof(float));
    absorb(&quad.color, sizeof(UiColor));
    const std::uint8_t textured = quad.textured ? 1u : 0u;
    absorb(&textured, 1);
  }
  return hash;
}

void nine_slice_quads(double x, double y, double w, double h, const studio::NineSlice& slice,
                      int image_width, int image_height, UiColor tint,
                      std::vector<UiQuad>* out) {
  if (out == nullptr || image_width <= 0 || image_height <= 0 || !(w > 0.0) || !(h > 0.0)) {
    return;
  }
  const double left = std::clamp<double>(slice.left, 0.0, image_width);
  const double top = std::clamp<double>(slice.top, 0.0, image_height);
  const double right = std::clamp<double>(slice.right, 0.0, image_width);
  const double bottom = std::clamp<double>(slice.bottom, 0.0, image_height);

  // Borders never consume more than the box: when they would, both sides scale
  // down together so the three destination cells always sum to the box.
  const double scale_x = (left + right) > w ? w / (left + right) : 1.0;
  const double scale_y = (top + bottom) > h ? h / (top + bottom) : 1.0;
  const double left_cell = left * scale_x;
  const double right_cell = right * scale_x;
  const double top_cell = top * scale_y;
  const double bottom_cell = bottom * scale_y;

  const double xs[4] = {x, x + left_cell, x + w - right_cell, x + w};
  const double ys[4] = {y, y + top_cell, y + h - bottom_cell, y + h};
  const double us[4] = {0.0, left / image_width, (image_width - right) / image_width, 1.0};
  const double vs[4] = {0.0, top / image_height, (image_height - bottom) / image_height, 1.0};

  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column) {
      UiQuad quad;
      quad.x0 = static_cast<float>(xs[column]);
      quad.y0 = static_cast<float>(ys[row]);
      quad.x1 = static_cast<float>(xs[column + 1]);
      quad.y1 = static_cast<float>(ys[row + 1]);
      quad.u0 = static_cast<float>(us[column]);
      quad.v0 = static_cast<float>(vs[row]);
      quad.u1 = static_cast<float>(us[column + 1]);
      quad.v1 = static_cast<float>(vs[row + 1]);
      quad.color = tint;
      quad.textured = true;
      if (!(quad.x1 > quad.x0) || !(quad.y1 > quad.y0)) continue;
      out->push_back(quad);
    }
  }
}

void bevel_quads(double x, double y, double w, double h, double depth, UiColor light,
                 UiColor base, UiColor dark, std::vector<UiQuad>* out) {
  if (out == nullptr || !(w > 0.0) || !(h > 0.0)) return;
  const double d = std::clamp(depth, 0.0, std::min(w, h) * 0.5);
  const auto push = [out](double x0, double y0, double x1, double y1, UiColor color) {
    UiQuad quad;
    quad.x0 = static_cast<float>(x0);
    quad.y0 = static_cast<float>(y0);
    quad.x1 = static_cast<float>(x1);
    quad.y1 = static_cast<float>(y1);
    quad.color = color;
    out->push_back(quad);
  };
  push(x, y, x + w, y + d, light);                        // top edge
  push(x, y + h - d, x + w, y + h, dark);                 // bottom edge
  push(x, y + d, x + d, y + h - d, light);                // left edge
  push(x + w - d, y + d, x + w, y + h - d, dark);         // right edge
  if (w > 2.0 * d && h > 2.0 * d) {
    push(x + d, y + d, x + w - d, y + h - d, base);       // inner fill
  }
}

void tessellate_ui(const UiRenderInputs& inputs, UiDrawList* out) {
  if (out == nullptr) return;
  const Theme& theme = inputs.theme;

  const auto text_of = [&inputs](const Node& node) -> std::string_view {
    const auto it = inputs.text.find(node.id);
    if (it != inputs.text.end()) return it->second;
    return node.text;
  };
  const auto ratio_of = [&inputs](const Node& node) {
    const auto it = inputs.ratio.find(node.id);
    return it == inputs.ratio.end() ? 0.0f : std::clamp(it->second, 0.0f, 1.0f);
  };
  const auto node_face = [&inputs](const Node& node) -> const FontAtlas& {
    return uses_strong_face(node) ? inputs.strong : inputs.regular;
  };
  const auto node_color = [&theme](const Node& node, std::string_view default_token) {
    return resolve_color(theme, node.style.theme.empty() ? default_token : node.style.theme);
  };

  for (const studio::LayoutEntry& entry : inputs.layout.nodes) {
    const Node* node = entry.node;
    if (node == nullptr) continue;
    const studio::LayoutRect& box = entry.bounds;
    const float x = static_cast<float>(box.x);
    const float y = static_cast<float>(box.y);
    const float w = static_cast<float>(box.w);
    const float h = static_cast<float>(box.h);
    if (!(w > 0.0f) || !(h > 0.0f)) continue;

    const bool focused = !inputs.focused_id.empty() && node->id == inputs.focused_id;
    const bool hovered = !inputs.hovered_id.empty() && node->id == inputs.hovered_id;
    const float pad_left = static_cast<float>(node->style.padding.left);

    switch (node->type) {
      case NodeType::Panel:
      case NodeType::WindowFrame:
      case NodeType::Dialog:
      case NodeType::TitleBar:
      case NodeType::Tooltip:
      case NodeType::ToastArea: {
        const UiColor base = node_color(*node, kTokenPanel);
        if (node->style.bevel) {
          bevel_quads(box.x, box.y, box.w, box.h, 3.0, lighten(base, 0.10f), base,
                      darken(base, 0.22f), &out->quads);
        } else {
          out->solid(x, y, x + w, y + h, base);
        }
        const bool bordered = node->type == NodeType::WindowFrame ||
                              node->type == NodeType::Dialog || node->type == NodeType::Tooltip;
        if (bordered) {
          const UiColor edge = resolve_color(theme, kTokenPanelEdge);
          out->solid(x, y, x + w, y + 1.0f, edge);
          out->solid(x, y + h - 1.0f, x + w, y + h, edge);
          out->solid(x, y + 1.0f, x + 1.0f, y + h - 1.0f, edge);
          out->solid(x + w - 1.0f, y + 1.0f, x + w, y + h - 1.0f, edge);
        }
        if (!node->text.empty()) {
          draw_text_centered(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                             resolve_color(theme, kTokenText), uses_strong_face(*node));
        }
        break;
      }
      case NodeType::BevelButton:
      case NodeType::MenuBar:
      case NodeType::ComboBox: {
        UiColor base = resolve_color(theme, kTokenButton);
        if (hovered) base = resolve_color(theme, kTokenButtonHover);
        if (focused) base = mix(base, resolve_color(theme, kTokenAccent), 0.18f);
        bevel_quads(box.x, box.y, box.w, box.h, 3.0, lighten(base, 0.16f), base,
                    darken(base, 0.28f), &out->quads);
        draw_text_centered(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                           node_color(*node, kTokenButtonText), uses_strong_face(*node));
        if (focused) focus_ring(out, box.x, box.y, box.w, box.h, resolve_color(theme, kTokenAccent));
        break;
      }
      case NodeType::TabStrip: {
        out->solid(x, y, x + w, y + h, resolve_color(theme, kTokenPanel));
        draw_text_centered(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                           node_color(*node, kTokenText), uses_strong_face(*node));
        if (focused) focus_ring(out, box.x, box.y, box.w, box.h, resolve_color(theme, kTokenAccent));
        break;
      }
      case NodeType::Label:
      case NodeType::RichText: {
        const float baseline = baseline_for(node_face(*node), box.y, box.h);
        const studio::Anchor anchor = node->layout.anchor;
        if (anchor == studio::Anchor::Top || anchor == studio::Anchor::Center ||
            anchor == studio::Anchor::Bottom || anchor == studio::Anchor::TopRight ||
            anchor == studio::Anchor::Right || anchor == studio::Anchor::BottomRight) {
          draw_text_aligned(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                            anchor, node_color(*node, kTokenText), uses_strong_face(*node));
        } else {
          draw_text(out, node_face(*node), text_of(*node), x + pad_left, baseline, x + w,
                    node_color(*node, kTokenText), uses_strong_face(*node));
        }
        break;
      }
      case NodeType::ProgressBar: {
        out->solid(x, y, x + w, y + h, resolve_color(theme, kTokenTrack));
        const float filled = w * ratio_of(*node);
        out->solid(x, y, x + filled, y + h, resolve_color(theme, kTokenAccent));
        if (!node->text.empty()) {
          draw_text_centered(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                             node_color(*node, kTokenAccentText), uses_strong_face(*node));
        }
        break;
      }
      case NodeType::Checkbox: {
        const float side = std::min(h, 20.0f);
        out->solid(x, y + (h - side) * 0.5f, x + side, y + (h + side) * 0.5f,
                   resolve_color(theme, kTokenTrack));
        if (ratio_of(*node) > 0.5f) {
          draw_text_centered(out, inputs.strong, "\xE2\x9C\x93", box.x, box.y, side, box.h,
                             resolve_color(theme, kTokenOk), true);
        }
        draw_text(out, node_face(*node), text_of(*node), x + side + 8.0f,
                  baseline_for(node_face(*node), box.y, box.h), x + w,
                  node_color(*node, kTokenText), uses_strong_face(*node));
        if (focused) focus_ring(out, box.x, box.y, box.w, box.h, resolve_color(theme, kTokenAccent));
        break;
      }
      case NodeType::GlossInput: {
        out->solid(x, y, x + w, y + h, resolve_color(theme, kTokenTrack));
        const UiColor edge = focused ? resolve_color(theme, kTokenAccent)
                                     : resolve_color(theme, kTokenPanelEdge);
        out->solid(x, y, x + w, y + 1.0f, edge);
        out->solid(x, y + h - 1.0f, x + w, y + h, edge);
        out->solid(x, y + 1.0f, x + 1.0f, y + h - 1.0f, edge);
        out->solid(x + w - 1.0f, y + 1.0f, x + w, y + h - 1.0f, edge);
        const float baseline = baseline_for(node_face(*node), box.y, box.h);
        const float pen = draw_text(out, node_face(*node), text_of(*node), x + pad_left + 4.0f,
                                    baseline, x + w - 4.0f, node_color(*node, kTokenText),
                                    uses_strong_face(*node));
        if (focused) {
          out->solid(pen + 1.0f, y + 4.0f, pen + 3.0f, y + h - 4.0f,
                     resolve_color(theme, kTokenAccent));
        }
        break;
      }
      case NodeType::Slider: {
        const float cy = y + h * 0.5f;
        out->solid(x, cy - 2.0f, x + w, cy + 2.0f, resolve_color(theme, kTokenTrack));
        const float filled = w * ratio_of(*node);
        out->solid(x, cy - 2.0f, x + filled, cy + 2.0f, resolve_color(theme, kTokenAccent));
        const float knob = 6.0f;
        out->solid(x + filled - knob, cy - knob, x + filled + knob, cy + knob,
                   resolve_color(theme, kTokenAccentText));
        if (focused) focus_ring(out, box.x, box.y, box.w, box.h, resolve_color(theme, kTokenAccent));
        break;
      }
      case NodeType::Image: {
        out->solid(x, y, x + w, y + h, resolve_color(theme, kTokenTrack));
        break;
      }
      default: {
        out->solid(x, y, x + w, y + h, node_color(*node, kTokenPanel));
        if (!node->text.empty()) {
          draw_text_centered(out, node_face(*node), text_of(*node), box.x, box.y, box.w, box.h,
                             node_color(*node, kTokenText), uses_strong_face(*node));
        }
        if (focused) focus_ring(out, box.x, box.y, box.w, box.h, resolve_color(theme, kTokenAccent));
        break;
      }
    }
  }
}

bool create_font_texture(SDL_Renderer* renderer, const FontAtlas& atlas, SDL_Texture** out_texture,
                         std::string* out_error) {
  if (out_texture == nullptr) return false;
  *out_texture = nullptr;
  const FontMetrics& metrics = atlas.metrics();
  if (renderer == nullptr || metrics.atlas_width <= 0 || metrics.atlas_height <= 0) {
    if (out_error != nullptr) *out_error = "invalid atlas or renderer";
    return false;
  }
  const std::size_t count = static_cast<std::size_t>(metrics.atlas_width) *
                            static_cast<std::size_t>(metrics.atlas_height);
  std::vector<std::uint32_t> pixels(count, 0x00FFFFFFu);
  const std::vector<std::uint8_t>& coverage = atlas.coverage();
  for (std::size_t i = 0; i < count && i < coverage.size(); ++i) {
    pixels[i] = (static_cast<std::uint32_t>(coverage[i]) << 24) | 0x00FFFFFFu;
  }
  SDL_Texture* texture =
      SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
                        metrics.atlas_width, metrics.atlas_height);
  if (texture == nullptr) {
    if (out_error != nullptr) *out_error = SDL_GetError();
    return false;
  }
  if (!SDL_UpdateTexture(texture, nullptr, pixels.data(),
                         metrics.atlas_width * static_cast<int>(sizeof(std::uint32_t)))) {
    if (out_error != nullptr) *out_error = SDL_GetError();
    SDL_DestroyTexture(texture);
    return false;
  }
  SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
  *out_texture = texture;
  return true;
}

void draw_ui_list(SDL_Renderer* renderer, SDL_Texture* regular_texture,
                  SDL_Texture* strong_texture, const UiDrawList& list) {
  if (renderer == nullptr || list.quads.empty()) return;
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

  std::vector<SDL_Vertex> vertices;
  std::vector<int> indices;
  vertices.reserve(256);
  indices.reserve(384);
  int batch_key = 0;
  const auto key_of = [](const UiQuad& quad) {
    return quad.textured ? (quad.strong ? 2 : 1) : 0;
  };
  const auto texture_of = [&](int key) -> SDL_Texture* {
    if (key == 1) return regular_texture;
    if (key == 2) return strong_texture;
    return nullptr;
  };
  const auto flush = [&]() {
    if (vertices.empty()) return;
    SDL_RenderGeometry(renderer, texture_of(batch_key), vertices.data(),
                       static_cast<int>(vertices.size()), indices.data(),
                       static_cast<int>(indices.size()));
    vertices.clear();
    indices.clear();
  };
  const auto to_fcolor = [](UiColor color) {
    return SDL_FColor{static_cast<float>(color.r) / 255.0f,
                      static_cast<float>(color.g) / 255.0f,
                      static_cast<float>(color.b) / 255.0f,
                      static_cast<float>(color.a) / 255.0f};
  };

  bool have_batch = false;
  for (const UiQuad& quad : list.quads) {
    const int key = key_of(quad);
    if (!have_batch) {
      batch_key = key;
      have_batch = true;
    } else if (key != batch_key) {
      flush();
      batch_key = key;
    }
    if (quad.textured && texture_of(key) == nullptr) continue;
    const int base = static_cast<int>(vertices.size());
    const SDL_FColor color = to_fcolor(quad.color);
    vertices.push_back(SDL_Vertex{{quad.x0, quad.y0}, color, {quad.u0, quad.v0}});
    vertices.push_back(SDL_Vertex{{quad.x1, quad.y0}, color, {quad.u1, quad.v0}});
    vertices.push_back(SDL_Vertex{{quad.x1, quad.y1}, color, {quad.u1, quad.v1}});
    vertices.push_back(SDL_Vertex{{quad.x0, quad.y1}, color, {quad.u0, quad.v1}});
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 0);
    indices.push_back(base + 2);
    indices.push_back(base + 3);
  }
  flush();
}

}  // namespace poko::render
