#include "poko/studio/ui_font_fallback.hpp"

#include <cstdio>
#include <string>
#include <utility>

namespace poko::studio {
namespace {

constexpr char32_t kMaxCodepoint = 0x10FFFF;

[[nodiscard]] bool is_surrogate(char32_t codepoint) {
  return codepoint >= 0xD800 && codepoint <= 0xDFFF;
}

[[nodiscard]] bool valid_codepoint(char32_t codepoint) {
  return codepoint <= kMaxCodepoint && !is_surrogate(codepoint);
}

[[nodiscard]] std::string codepoint_label(char32_t codepoint) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "U+%04X", static_cast<unsigned>(codepoint));
  return buffer;
}

[[nodiscard]] std::string range_label(const CodepointRange& range) {
  return codepoint_label(range.start) + ".." + codepoint_label(range.end);
}

[[nodiscard]] FontRegistration fail(std::string_view code, std::string message) {
  return FontRegistration{std::string(code), std::move(message)};
}

}  // namespace

bool FontFace::covers(char32_t codepoint) const {
  for (const CodepointRange& range : coverage)
    if (codepoint >= range.start && codepoint <= range.end) return true;
  return false;
}

FontRegistration FontChain::add_face(FontFace face) {
  if (face.name.empty()) return fail("invalid_name", "font face name is empty");

  for (const CodepointRange& range : face.coverage) {
    if (range.start > range.end)
      return fail("invalid_range", "range " + range_label(range) + " starts after it ends");
    if (range.end > kMaxCodepoint)
      return fail("invalid_range", "range " + range_label(range) + " ends past U+10FFFF");
  }

  if (find(face.name) != nullptr)
    return fail("duplicate_face", "font face \"" + face.name + "\" is already registered");
  if (faces_.size() >= kMaxFallbackDepth)
    return fail("depth_limit", "font fallback depth is limited to 3 faces");

  faces_.push_back(std::move(face));
  return FontRegistration{};
}

const FontFace* FontChain::find(std::string_view name) const {
  for (const FontFace& face : faces_)
    if (std::string_view{face.name} == name) return &face;
  return nullptr;
}

const FontFace* FontChain::game_face() const {
  return faces_.empty() ? nullptr : &faces_.front();
}

GlyphResolution FontChain::resolve(char32_t codepoint) const {
  if (!valid_codepoint(codepoint)) {
    GlyphResolution result;
    result.codepoint = codepoint;
    result.code = "invalid_codepoint";
    return result;
  }

  for (const FontFace& face : faces_) {
    if (!face.covers(codepoint)) continue;
    GlyphResolution result;
    result.face = face.name;
    result.codepoint = codepoint;
    return result;
  }

  GlyphResolution result;
  result.codepoint = codepoint;
  result.code = "missing_glyph";
  result.warning = "missing glyph " + codepoint_label(codepoint);
  return result;
}

bool FontChain::subset_required(std::string_view face_name,
                                const std::vector<char32_t>& codepoints) const {
  if (faces_.empty()) return false;
  const FontFace* fallback = find(face_name);
  if (fallback == nullptr) return false;
  const FontFace* game = game_face();
  if (fallback == game) return false;

  for (char32_t codepoint : codepoints) {
    const GlyphResolution resolution = resolve(codepoint);
    if (!resolution.ok()) continue;
    if (std::string_view{*resolution.face} != face_name) continue;
    if (!game->covers(codepoint)) return true;
  }
  return false;
}

}  // namespace poko::studio
