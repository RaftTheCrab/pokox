// AST-05 acceptance: a CJK-capable font ships only the glyphs the game uses.
#include "poko/resource/sdf_font.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::resource;

FontSource cjk_face() {
  return FontSource{
      "font-source-sha256",
      {
          {U' ', U'~'},              // basic Latin
          {U'\u25A1', U'\u25A1'},   // mandatory tofu
          {U'\u3040', U'\u30FF'},   // kana
          {U'\u3400', U'\u4DBF'},   // CJK extension A
          {U'\u4E00', U'\u9FFF'},   // CJK unified ideographs
          {U'\U0001F300', U'\U0001FAFF'}, // emoji/pictographs
      }};
}
}  // namespace

int main() {
  // --- ACCEPTANCE: CJK subset only used glyphs --------------------------
  {
    const FontSource face = cjk_face();
    FontTextInput input;
    // UI uses "Play 世界" and a duplicate 世界 in another label.
    input.ui_strings = {"Play \xE4\xB8\x96\xE7\x95\x8C", "\xE4\xB8\x96\xE7\x95\x8C"};
    // Mute literal uses "猫" (cat) plus ASCII punctuation.
    input.mute_literals = {"\xE7\x8C\xAB!"};

    const SdfFontPlan plan = build_sdf_font_plan(face, input);
    CHECK(plan.ok());
    CHECK(contains_glyph(plan, U'\u4E16')); // 世
    CHECK(contains_glyph(plan, U'\u754C')); // 界
    CHECK(contains_glyph(plan, U'\u732B')); // 猫
    CHECK(contains_glyph(plan, kTofuCodepoint));
    CHECK(contains_glyph(plan, U'P'));
    CHECK(contains_glyph(plan, U' '));

    // These CJK glyphs exist in the source face but were not referenced, so
    // they must not ship.
    CHECK(!contains_glyph(plan, U'\u4E00'));
    CHECK(!contains_glyph(plan, U'\u9FFF'));
    CHECK(!contains_glyph(plan, U'\u65E5'));

    // The source advertises tens of thousands of glyphs (this face covers
    // 29,664: Latin 95 + tofu 1 + kana 192 + CJK ext A 6,592 + CJK unified
    // 20,992 + emoji 1,792); the subset carries only the unique characters
    // from the two inputs plus tofu.
    CHECK(advertised_glyph_count(face) > 20000);
    CHECK(plan.glyphs.size() < 16);
    CHECK(plan.glyphs.size() * 1000 < advertised_glyph_count(face));

    // Sorted and unique, independent of source-string order.
    CHECK(std::is_sorted(plan.glyphs.begin(), plan.glyphs.end()));
    CHECK(std::adjacent_find(plan.glyphs.begin(), plan.glyphs.end()) == plan.glyphs.end());
  }

  // --- Deterministic across input ordering and duplicates ---------------
  {
    const FontSource face = cjk_face();
    FontTextInput a;
    a.ui_strings = {"abc", "\xE4\xB8\x96\xE7\x95\x8C"};
    a.mute_literals = {"cab", "\xE7\x95\x8C"};
    FontTextInput b;
    b.ui_strings = {"\xE7\x95\x8C", "cba"};
    b.mute_literals = {"\xE4\xB8\x96", "abc"};
    const SdfFontPlan pa = build_sdf_font_plan(face, a);
    const SdfFontPlan pb = build_sdf_font_plan(face, b);
    CHECK(pa.ok() && pb.ok());
    CHECK(pa.glyphs == pb.glyphs);
    CHECK(pa.slots == pb.slots);
    CHECK(pa.fingerprint == pb.fingerprint);
  }

  // --- Packing -----------------------------------------------------------
  {
    // 260 glyphs need two 16x16 pages. Build codepoints from ASCII + CJK.
    FontSource face{"hash", {{U' ', U'~'}, {U'\u25A1', U'\u25A1'},
                              {U'\u4E00', U'\u9FFF'}}};
    FontTextInput input;
    std::string text;
    // 259 consecutive CJK codepoints, encoded manually as valid 3-byte UTF-8.
    for (std::uint32_t cp = 0x4e00; cp < 0x4e00 + 259; ++cp) {
      text.push_back(static_cast<char>(0xe0u | (cp >> 12)));
      text.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3fu)));
      text.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    }
    input.ui_strings.push_back(text);
    const SdfFontPlan plan = build_sdf_font_plan(face, input);
    CHECK(plan.ok());
    CHECK(plan.glyphs.size() == 260); // 259 CJK + tofu
    CHECK(plan.page_count == 2);
    CHECK(plan.slots[0].page == 0 && plan.slots[0].x == 0 && plan.slots[0].y == 0);
    CHECK(plan.slots[255].page == 0);
    CHECK(plan.slots[256].page == 1 && plan.slots[256].x == 0 && plan.slots[256].y == 0);
    for (const GlyphSlot& slot : plan.slots) {
      CHECK(slot.x + slot.width <= kSdfAtlasSize);
      CHECK(slot.y + slot.height <= kSdfAtlasSize);
    }
  }

  // --- Strict UTF-8 ------------------------------------------------------
  {
    const FontSource face = cjk_face();
    FontTextInput bad;
    bad.ui_strings = {std::string("\xC0\xAF", 2)}; // overlong '/'
    CHECK(build_sdf_font_plan(face, bad).error == FontError::invalid_utf8);
    bad.ui_strings = {std::string("\xED\xA0\x80", 3)}; // encoded surrogate
    CHECK(build_sdf_font_plan(face, bad).error == FontError::invalid_utf8);
    bad.ui_strings = {std::string("\xF4\x90\x80\x80", 4)}; // > U+10FFFF
    CHECK(build_sdf_font_plan(face, bad).error == FontError::invalid_utf8);
    bad.ui_strings = {std::string("\xE4\xB8", 2)}; // truncated
    CHECK(build_sdf_font_plan(face, bad).error == FontError::invalid_utf8);
  }

  // --- Missing glyph fails closed ---------------------------------------
  {
    FontSource latin{"latin-hash", {{U' ', U'~'}, {kTofuCodepoint, kTofuCodepoint}}};
    FontTextInput input;
    input.ui_strings = {"hello \xE4\xB8\x96"}; // 世 not covered
    const SdfFontPlan plan = build_sdf_font_plan(latin, input);
    CHECK(plan.error == FontError::missing_glyph);
    CHECK(plan.problem_codepoint == U'\u4E16');
  }

  // --- Source/font identity is in the fingerprint -----------------------
  {
    FontTextInput input;
    input.ui_strings = {"abc"};
    FontSource first = cjk_face();
    FontSource second = first;
    second.source_hash = "other-font";
    const SdfFontPlan a = build_sdf_font_plan(first, input);
    const SdfFontPlan b = build_sdf_font_plan(second, input);
    CHECK(a.ok() && b.ok() && a.fingerprint != b.fingerprint);
    first.source_hash.clear();
    CHECK(build_sdf_font_plan(first, input).error == FontError::empty_source_font);
  }

  // --- Empty UI still ships tofu, not a zero-glyph invalid font ----------
  {
    const SdfFontPlan plan = build_sdf_font_plan(cjk_face(), FontTextInput{});
    CHECK(plan.ok() && plan.glyphs.size() == 1 && plan.glyphs[0] == kTofuCodepoint);
    CHECK(plan.page_count == 1);
  }

  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("AST-05 SDF font atlas: CJK subset only used glyphs passed");
  return 0;
}
