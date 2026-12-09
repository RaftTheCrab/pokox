#include "poko/publishing/word_key.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-03 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  // RFC 4231 test case 1 pins the shared HMAC primitive before truncation.
  const std::vector<std::uint8_t> rfc_key(20, 0x0b);
  const std::string rfc_message = "Hi There";
  const std::vector<std::uint8_t> rfc_bytes(rfc_message.begin(), rfc_message.end());
  const auto rfc = word_key_from_canonical(rfc_key, rfc_bytes);
  check(rfc == "b0344c61d8db38535ca8afceaf0bf12b",
        "RFC 4231 HMAC prefix changed");

  const std::vector<std::uint8_t> salt_a{
      0x10, 0x22, 0x34, 0x46, 0x58, 0x6a, 0x7c, 0x8e,
      0x90, 0xa2, 0xb4, 0xc6, 0xd8, 0xea, 0xfc, 0x0e};
  std::vector<std::uint8_t> salt_b = salt_a;
  salt_b.back() ^= 1;

  const auto first = derive_word_key_v1(salt_a, "WobblyMango");
  const auto replay = derive_word_key_v1(salt_a, "WobblyMango");
  const auto different_salt = derive_word_key_v1(salt_b, "WobblyMango");
  const auto different_order = derive_word_key_v1(salt_a, "MangoWobbly");
  check(first && first->size() == 32, "WordKey shape");
  check(first == replay, "same Worker/Studio inputs diverged");
  check(first != different_salt, "game salt did not bind WordKey");
  check(first != different_order, "symbol order did not bind WordKey");
  check(std::all_of(first->begin(), first->end(), [](char c) {
          return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }),
        "WordKey is not lowercase hex");
  check(!derive_word_key_v1({}, "WobblyMango"), "empty salt accepted");
  check(!derive_word_key_v1(salt_a, ""), "empty word accepted");

  std::cout << "VER-03 WordKey derivation goldens passed\n";
}
