// PokoX release-record trust anchor — PUBLIC material, committed by design.
//
// This is the Ed25519 public key whose private half is the operator-held
// POKO_RELEASE_SECRET (never in the repo, never in CI). The client
// (SceneDelivery) and the Studio publish CLI bake this key in and refuse any
// release record or publish receipt whose `developer_sig` does not verify
// under it — a compromised registry cannot serve re-signed lies.
//
// Regenerate with `POKO_RELEASE_SECRET=... node tools/release/derive-anchor.mjs`
// after a key rotation (docs/plan/14-v1-release-and-ops-runbook.md).
// Derived this session from the production POKO_RELEASE_SECRET.
#ifndef POKO_RELEASE_ANCHOR_H
#define POKO_RELEASE_ANCHOR_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace poko::release {

inline constexpr const char* kReleasePubkeyHex =
    "8b1841566b57a1bbf23b6f4c2397ae8373894b8a7142f049763933aa53dd6a97";

// Decodes kReleasePubkeyHex into the 32 raw key bytes. Returns false only if
// the committed constant is malformed — a build-time data error, never a
// runtime condition.
[[nodiscard]] inline bool release_pubkey_raw(std::array<std::uint8_t, 32>& out) {
  static constexpr char kHex[] = "0123456789abcdef";
  auto nibble = [](char c) -> int {
    for (int i = 0; i < 16; ++i) {
      if (kHex[i] == c) return i;
    }
    return -1;
  };
  for (std::size_t i = 0; i < 32; ++i) {
    const int hi = nibble(kReleasePubkeyHex[2 * i]);
    const int lo = nibble(kReleasePubkeyHex[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
  }
  return true;
}

}  // namespace poko::release

#endif  // POKO_RELEASE_ANCHOR_H
