#include "poko/publishing/glyph_table.hpp"

#include <cstdlib>
#include <iostream>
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

  // Public table goldens span the scripts called out by the multilingual gate.
  for (std::string_view symbol : {"A", "é", "Ω", "Ж", "界", "ش", "한"}) {
    const auto first = glyph_token_v1(symbol);
    const auto second = glyph_token_v1(symbol);
    check(first && !first->empty(), "language symbol has no token");
    check(first == second, "language symbol token is not deterministic");
  }

  const auto canonical = canonical_glyph_bytes_v1("UP");
  check(canonical && canonical->size() == 13, "UP canonical size");
  check((*canonical)[0] == 1 && (*canonical)[4] == 0x1F,
        "canonical version or separator");
  const std::string payload(canonical->begin() + 1, canonical->end());
  check(payload == std::string("9.?\x1F" "822.25", 12), "pinned canonical bytes");
  std::cout << "VER-01 glyph table multilingual goldens passed\n";
}
