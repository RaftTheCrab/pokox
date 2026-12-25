// Known-answer tests for the vendored verify-only Ed25519
// (third_party/ed25519). Pins three layers:
//   1. RFC 8032 §7.1 Ed25519 verification vectors (TEST 1–3), fetched this
//      session from https://www.rfc-editor.org/rfc/rfc8032.txt.
//   2. A cross-check signature produced by Node's OpenSSL-backed
//      `crypto.sign` over a fixed message (interop with the signing side).
//   3. Tamper refusals: a flipped signature bit, a flipped message byte, and
//      a wrong public key must all fail — the client's refuse-on-tamper
//      behavior rests on this.
#include "ed25519_verify.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)

std::vector<std::uint8_t> from_hex(const std::string& hex) {
  std::vector<std::uint8_t> out;
  out.reserve(hex.size() / 2);
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    const int hi = nibble(hex[i]);
    const int lo = nibble(hex[i + 1]);
    if (hi < 0 || lo < 0) return {};
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return out;
}

bool verify_hex(const std::string& sig_hex, const std::string& msg_hex,
                const std::string& pk_hex) {
  const auto sig = from_hex(sig_hex);
  const auto msg = from_hex(msg_hex);
  const auto pk = from_hex(pk_hex);
  return pokox_ed25519_verify(sig.data(), msg.data(),
                              static_cast<unsigned long long>(msg.size()),
                              pk.data()) == 1;
}

}  // namespace

int main() {
  // RFC 8032 §7.1 — TEST 1 (empty message).
  CHECK(verify_hex(
      "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
      "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
      "",
      "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"));

  // RFC 8032 §7.1 — TEST 2 (1 byte).
  CHECK(verify_hex(
      "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
      "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
      "72",
      "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"));

  // RFC 8032 §7.1 — TEST 3 (2 bytes).
  CHECK(verify_hex(
      "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
      "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a",
      "af82",
      "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025"));

  // Cross-check: signature over a fixed message produced by Node's OpenSSL
  // backend with the RFC 8032 TEST 2 key — the signing side (control plane)
  // and this verifier must agree byte-for-byte.
  CHECK(verify_hex(
      "7738e6af7ce31ae579f1baf851548be69354c90cfc97b35cf2d0e25d2d8c95247"
      "54e08171464befcfbe8bc0a1e5f76c8b457e1122fb58d1510329a2f38282000",
      "706f6b6f782072656c656173652d7265636f72642063726f73732d636865636b207631",
      "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"));

  // Tamper refusals: the same TEST 2 vector, perturbed one bit at a time.
  {
    const std::string sig =
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00";
    std::string flipped = sig;
    flipped[3] = flipped[3] == 'a' ? 'b' : 'a';  // one bit in the signature
    CHECK(!verify_hex(flipped, "72",
                      "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"));
  }
  {
    // One bit in the message.
    CHECK(!verify_hex(
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        "73",
        "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"));
  }
  {
    // The right signature under the wrong public key (RFC TEST 3's key).
    CHECK(!verify_hex(
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        "72",
        "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025"));
  }

  if (g_failures == 0) std::printf("ed25519_verify_test: all vectors pass\n");
  return g_failures == 0 ? 0 : 1;
}
