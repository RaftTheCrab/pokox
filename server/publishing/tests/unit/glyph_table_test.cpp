#include "poko/publishing/glyph_table.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-01 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  check(glyph_token_v1("U") == "9.?", "U override changed");
  check(glyph_token_v1("P") == "822.25", "P override changed");
  check(!glyph_token_v1("UP"), "multiple symbols accepted as one");
  check(!split_utf8_symbols(std::string("\xC0\xAF", 2)), "overlong UTF-8 accepted");
  check(!split_utf8_symbols(std::string("\xED\xA0\x80", 3)), "surrogate accepted");
  check(!split_utf8_symbols(std::string("\xF4\x90\x80\x80", 4)), "above U+10FFFF accepted");
  check(!split_utf8_symbols(std::string("\xE2\x82", 2)), "truncated sequence accepted");

  // Symbols from Latin, Greek, Cyrillic, CJK, Arabic and Hangul, written as
  // explicit UTF-8 bytes so the source encoding of the compiler is irrelevant.
  const std::string symbols[] = {
      "A",
      "\xC3\xA9",          // U+00E9
      "\xCE\xA9",          // U+03A9 Greek capital omega
      "\xD0\x96",          // U+0416 Cyrillic zhe
      "\xE7\x95\x8C",      // U+754C CJK
      "\xD8\xB4",          // U+0634 Arabic sheen
      "\xED\x95\x9C",      // U+D55C Hangul han
  };
  for (const std::string& symbol : symbols) {
    const auto first = glyph_token_v1(symbol);
    const auto second = glyph_token_v1(symbol);
    check(first && !first->empty(), "language symbol has no token");
    check(first == second, "language symbol token is not deterministic");
  }

  // "UP" -> 0x01, "9.?", 0x1F, "822.25" : 1 + 3 + 1 + 6 = 11 bytes.
  const auto canonical = canonical_glyph_bytes_v1("UP");
  check(canonical && canonical->size() == 11, "UP canonical size");
  check((*canonical)[0] == 1 && (*canonical)[4] == 0x1F,
        "canonical version or separator");
  const std::string payload(canonical->begin() + 1, canonical->end());
  check(payload == std::string("9.?\x1F" "822.25", 10), "pinned canonical bytes");

  check(!canonical_glyph_bytes_v1(""), "empty word accepted");
  std::cout << "VER-01 glyph table multilingual goldens passed\n";
}
