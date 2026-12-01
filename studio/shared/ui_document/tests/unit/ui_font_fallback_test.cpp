// LOC-05: font fallback chain. Asserts that resolution walks the game,
// platform and system faces in registration order, skipping faces that do not
// cover the codepoint and letting the first match win; that every range edge is
// inclusive and the values just outside are not; that a total miss yields no
// face and the warning "missing glyph U+XXXX" with uppercase hex and at least
// four digits; that surrogates and out-of-Unicode input report their own error;
// that a fourth face, duplicate names and malformed ranges are rejected; and
// that subset planning leaves CJK to the platform font unless the game face
// already bundles it.
#include "poko/studio/ui_font_fallback.hpp"

#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using namespace poko::studio;

CodepointRange range(char32_t start, char32_t end) {
  return CodepointRange{start, end};
}

FontFace make_face(std::string name, std::vector<CodepointRange> coverage, bool sdf = true) {
  FontFace face;
  face.name = std::move(name);
  face.coverage = std::move(coverage);
  face.sdf = sdf;
  return face;
}

void test_chain_order() {
  FontChain chain;
  CHECK(chain.empty());
  CHECK(chain.size() == 0);
  CHECK(chain.game_face() == nullptr);

  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A)}, true)).ok());
  CHECK(chain.add_face(make_face("platform", {range(0x4E00, 0x9FFF)}, false)).ok());
  CHECK(chain.add_face(make_face("system", {range(0x1F600, 0x1F64F)}, false)).ok());
  CHECK(chain.size() == 3);
  CHECK(!chain.empty());
  CHECK(chain.game_face() != nullptr);
  CHECK(chain.game_face()->name == "game");
  CHECK(chain.faces().size() == 3);
  CHECK(chain.faces()[0].sdf);
  CHECK(!chain.faces()[1].sdf);
  CHECK(chain.find("platform") != nullptr);
  CHECK(chain.find("platform")->coverage.size() == 1);
  CHECK(chain.find("absent") == nullptr);

  const GlyphResolution latin = chain.resolve(0x0041);
  CHECK(latin.ok());
  CHECK(latin.face == std::string{"game"});
  CHECK(latin.codepoint == 0x0041);
  CHECK(latin.code.empty());
  CHECK(latin.warning.empty());

  const GlyphResolution cjk = chain.resolve(0x4E2D);
  CHECK(cjk.ok());
  CHECK(cjk.face == std::string{"platform"});

  const GlyphResolution emoji = chain.resolve(0x1F600);
  CHECK(emoji.ok());
  CHECK(emoji.face == std::string{"system"});

  FontChain blank;
  CHECK(blank.add_face(make_face("game", {})).ok());
  CHECK(blank.add_face(make_face("platform", {range(0x0041, 0x005A)})).ok());
  CHECK(blank.resolve(0x0041).face == std::string{"platform"});
}

void test_first_match_wins() {
  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A)})).ok());
  CHECK(chain.add_face(make_face("platform", {range(0x005A, 0x007A)})).ok());
  CHECK(chain.add_face(make_face("system", {range(0x0061, 0x10FFFF)})).ok());

  CHECK(chain.resolve(0x005A).face == std::string{"game"});
  CHECK(chain.resolve(0x0061).face == std::string{"platform"});
  CHECK(chain.resolve(0x1F600).face == std::string{"system"});
}

void test_missing() {
  FontChain empty;
  GlyphResolution miss = empty.resolve(0x0041);
  CHECK(!miss.ok());
  CHECK(!miss.face.has_value());
  CHECK(miss.codepoint == 0x0041);
  CHECK(miss.code == "missing_glyph");
  CHECK(miss.warning == "missing glyph U+0041");

  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A)})).ok());
  miss = chain.resolve(0x0061);
  CHECK(!miss.ok());
  CHECK(!miss.face.has_value());
  CHECK(miss.code == "missing_glyph");
  CHECK(miss.warning == "missing glyph U+0061");

  miss = chain.resolve(0x1F600);
  CHECK(miss.code == "missing_glyph");
  CHECK(miss.warning == "missing glyph U+1F600");

  miss = chain.resolve(0x0000);
  CHECK(miss.warning == "missing glyph U+0000");

  miss = chain.resolve(0x00AB);
  CHECK(miss.warning == "missing glyph U+00AB");

  miss = chain.resolve(0xABCDE);
  CHECK(miss.warning == "missing glyph U+ABCDE");
}

void test_invalid_input() {
  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0000, 0x10FFFF)})).ok());

  const char32_t surrogates[] = {0xD800, 0xDBFF, 0xDC00, 0xDFFF};
  for (char32_t codepoint : surrogates) {
    const GlyphResolution invalid = chain.resolve(codepoint);
    CHECK(!invalid.ok());
    CHECK(!invalid.face.has_value());
    CHECK(invalid.codepoint == codepoint);
    CHECK(invalid.code == "invalid_codepoint");
    CHECK(invalid.warning.empty());
  }

  CHECK(chain.resolve(0x110000).code == "invalid_codepoint");
  CHECK(chain.resolve(0xFFFFFFFF).code == "invalid_codepoint");

  CHECK(chain.resolve(0xD7FF).ok());
  CHECK(chain.resolve(0xE000).ok());
  CHECK(chain.resolve(0x10FFFF).ok());
  CHECK(chain.resolve(0x10FFFF).face == std::string{"game"});
}

void test_depth_limit() {
  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A)})).ok());
  CHECK(chain.add_face(make_face("platform", {range(0x4E00, 0x9FFF)})).ok());
  CHECK(chain.add_face(make_face("system", {range(0x1F600, 0x1F64F)})).ok());

  const FontRegistration fourth = chain.add_face(make_face("extra", {range(0x0061, 0x007A)}));
  CHECK(!fourth.ok());
  CHECK(fourth.code == "depth_limit");
  CHECK(!fourth.message.empty());
  CHECK(chain.size() == 3);
  CHECK(chain.find("extra") == nullptr);
  CHECK(chain.resolve(0x0061).code == "missing_glyph");
}

void test_range_validation() {
  FontChain inverted;
  const FontRegistration bad = inverted.add_face(make_face("game", {range(0x005A, 0x0041)}));
  CHECK(!bad.ok());
  CHECK(bad.code == "invalid_range");
  CHECK(!bad.message.empty());
  CHECK(inverted.empty());

  FontChain past;
  CHECK(past.add_face(make_face("game", {range(0x0041, 0x110000)})).code == "invalid_range");
  CHECK(past.empty());

  FontChain start_past;
  CHECK(start_past.add_face(make_face("game", {range(0x110000, 0x110001)})).code ==
        "invalid_range");
  CHECK(start_past.empty());

  FontChain mixed;
  CHECK(mixed.add_face(make_face("game", {range(0x0041, 0x005A), range(0x0061, 0x0060)}))
            .code == "invalid_range");
  CHECK(mixed.empty());
  CHECK(mixed.find("game") == nullptr);

  FontChain ceiling;
  CHECK(ceiling.add_face(make_face("game", {range(0x10FFFD, 0x10FFFF)})).ok());
  CHECK(ceiling.resolve(0x10FFFF).ok());
  CHECK(ceiling.resolve(0x10FFFD).ok());
  CHECK(ceiling.resolve(0x110000).code == "invalid_codepoint");
}

void test_face_names() {
  FontChain chain;
  const FontRegistration empty = chain.add_face(make_face("", {range(0x0041, 0x005A)}));
  CHECK(!empty.ok());
  CHECK(empty.code == "invalid_name");
  CHECK(chain.empty());

  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A)})).ok());
  const FontRegistration duplicate = chain.add_face(make_face("game", {range(0x4E00, 0x9FFF)}));
  CHECK(!duplicate.ok());
  CHECK(duplicate.code == "duplicate_face");
  CHECK(chain.size() == 1);
  CHECK(chain.faces()[0].coverage.size() == 1);
  CHECK(chain.resolve(0x4E2D).code == "missing_glyph");
}

void test_boundaries() {
  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A), range(0x0061, 0x007A)}))
            .ok());
  CHECK(chain.add_face(make_face("platform", {range(0x4E00, 0x9FFF), range(0x3040, 0x30FF)}))
            .ok());
  CHECK(chain.add_face(make_face("system",
                                 {range(0x1F600, 0x1F64F), range(0x10FFFD, 0x10FFFF)}))
            .ok());

  struct Edge {
    char32_t codepoint;
    const char* face;
  };
  const Edge edges[] = {
      {0x0041, "game"},       {0x005A, "game"},       {0x0061, "game"},
      {0x007A, "game"},       {0x4E00, "platform"},   {0x9FFF, "platform"},
      {0x3040, "platform"},   {0x30FF, "platform"},   {0x1F600, "system"},
      {0x1F64F, "system"},    {0x10FFFD, "system"},   {0x10FFFF, "system"},
  };
  for (const Edge& edge : edges) {
    const GlyphResolution resolution = chain.resolve(edge.codepoint);
    CHECK(resolution.ok());
    CHECK(resolution.face.has_value() && *resolution.face == edge.face);
  }

  const char32_t outside[] = {0x0040, 0x005B, 0x0060, 0x007B,   0x4DFF,     0xA000,
                              0x303F, 0x3100, 0x1F5FF, 0x1F650, 0x10FFFC};
  for (char32_t codepoint : outside) {
    CHECK(chain.resolve(codepoint).code == "missing_glyph");
  }

  FontChain single;
  CHECK(single.add_face(make_face("only", {range(0x00E9, 0x00E9)})).ok());
  CHECK(single.resolve(0x00E9).ok());
  CHECK(single.resolve(0x00E8).code == "missing_glyph");
  CHECK(single.resolve(0x00EA).code == "missing_glyph");

  FontChain shared;
  CHECK(shared.add_face(make_face("first", {range(0x0041, 0x005A)})).ok());
  CHECK(shared.add_face(make_face("second", {range(0x005A, 0x007A)})).ok());
  CHECK(shared.resolve(0x005A).face == std::string{"first"});
  CHECK(shared.resolve(0x005B).face == std::string{"second"});
}

void test_subset_planning() {
  FontChain chain;
  CHECK(chain.add_face(make_face("game", {range(0x0041, 0x005A), range(0x0061, 0x007A)}))
            .ok());
  CHECK(chain.add_face(make_face("platform", {range(0x4E00, 0x9FFF)})).ok());
  CHECK(chain.add_face(make_face("system", {range(0x1F600, 0x1F64F)})).ok());

  CHECK(chain.subset_required("platform", {0x4E2D}));
  CHECK(chain.subset_required("system", {0x1F600}));
  CHECK(!chain.subset_required("platform", {0x0041}));
  CHECK(!chain.subset_required("system", {0x0041}));
  CHECK(chain.subset_required("platform", {0x4E2D, 0x1F600}));
  CHECK(chain.subset_required("system", {0x4E2D, 0x1F600}));
  CHECK(!chain.subset_required("platform", {0x1F600}));
  CHECK(!chain.subset_required("system", {0x4E2D}));
  CHECK(!chain.subset_required("game", {0x0041}));
  CHECK(!chain.subset_required("game", {0x4E2D}));
  CHECK(!chain.subset_required("absent", {0x4E2D}));
  CHECK(!chain.subset_required("platform", {}));
  CHECK(!chain.subset_required("platform", {0xD800}));

  FontChain cjk_bundled;
  CHECK(cjk_bundled
            .add_face(make_face("game", {range(0x0041, 0x005A), range(0x4E00, 0x9FFF)}))
            .ok());
  CHECK(cjk_bundled.add_face(make_face("platform", {range(0x4E00, 0x9FFF)})).ok());
  CHECK(cjk_bundled.resolve(0x4E2D).face == std::string{"game"});
  CHECK(!cjk_bundled.subset_required("platform", {0x4E2D}));

  FontChain empty;
  CHECK(!empty.subset_required("platform", {0x4E2D}));
  CHECK(empty.resolve(0x4E2D).code == "missing_glyph");
}

}  // namespace

int main() {
  test_chain_order();
  test_first_match_wins();
  test_missing();
  test_invalid_input();
  test_depth_limit();
  test_range_validation();
  test_face_names();
  test_boundaries();
  test_subset_planning();
  if (failures != 0) {
    std::fprintf(stderr, "ui_font_fallback_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_font_fallback_test: all checks passed\n");
  return 0;
}
