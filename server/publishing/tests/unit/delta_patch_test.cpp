#include "poko/publishing/delta_patch.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-13 failed: " << message << '\n';
    std::exit(1);
  }
}

const std::vector<std::uint8_t> kRegistryKey{0x44, 0x45, 0x4c, 0x54, 0x41, 0x2d, 0x6b, 0x31};

std::string sign(std::string_view text) {
  const auto mac = poko::net::hmac_sha256(
      kRegistryKey, reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
  return installer_hex(mac);
}

bool verify(std::string_view text, std::string_view signature) { return sign(text) == signature; }

DeltaPatchDescriptor describe(const std::vector<std::uint8_t>& base,
                              const std::vector<std::uint8_t>& target,
                              const std::vector<std::uint8_t>& patch) {
  DeltaPatchDescriptor d;
  d.from_word_key = "00112233445566778899aabbccddeeff";
  d.to_word_key = "ffeeddccbbaa99887766554433221100";
  d.base_sha256 = bytes_sha256_hex(base);
  d.target_sha256 = bytes_sha256_hex(target);
  d.target_size = target.size();
  d.patch_sha256 = bytes_sha256_hex(patch);
  d.registry_signature = sign(delta_patch_signed_text(d));
  return d;
}
}  // namespace

int main() {
  std::vector<std::uint8_t> base(8192);
  for (std::size_t i = 0; i < base.size(); ++i) {
    base[i] = static_cast<std::uint8_t>((i * 17u + 3u) & 0xFFu);
  }
  // Target: same head and tail, 300 changed bytes in the middle, 50 bytes longer.
  std::vector<std::uint8_t> target = base;
  for (std::size_t i = 4000; i < 4300; ++i) target[i] ^= 0x5A;
  target.insert(target.begin() + 4300, 50, 0xEE);

  check(delta_patch_r2_key("00112233445566778899aabbccddeeff",
                           "ffeeddccbbaa99887766554433221100") ==
            "patches/00112233445566778899aabbccddeeff/ffeeddccbbaa99887766554433221100.pkdp",
        "R2 key is not the WordKey pair");

  const auto ops = diff_prefix_suffix(base, target);
  const auto patch = encode_patch(ops);
  check(patch.size() < target.size() / 4, "delta is not smaller than a full download");

  const auto decoded = decode_patch(patch);
  check(decoded && decoded->size() == ops.size(), "encode/decode round trip");

  const DeltaPatchDescriptor good = describe(base, target, patch);

  // Acceptance: patch applies and verifies.
  const auto applied = apply_delta_patch(good, base, patch, verify);
  check(applied.ok(), "genuine patch rejected");
  check(applied.target == target, "rebuilt target differs");

  // Identity and full-rewrite edge cases.
  {
    const auto same = encode_patch(diff_prefix_suffix(base, base));
    const auto r = apply_delta_patch(describe(base, base, same), base, same, verify);
    check(r.ok() && r.target == base, "identity patch failed");
    const std::vector<std::uint8_t> tiny{1, 2, 3};
    const auto rewrite = encode_patch(diff_prefix_suffix(base, tiny));
    const auto r2 = apply_delta_patch(describe(base, tiny, rewrite), base, rewrite, verify);
    check(r2.ok() && r2.target == tiny, "shrinking patch failed");
  }

  // Wrong base installed on the device: refused before any op runs.
  {
    auto other_base = base;
    other_base[0] ^= 1;
    const auto r = apply_delta_patch(good, other_base, patch, verify);
    check(r.error == PatchError::base_mismatch && r.target.empty(), "wrong base accepted");
  }

  // Patch bytes corrupted in transit or on R2.
  {
    auto corrupt = patch;
    corrupt[corrupt.size() / 2] ^= 0x10;
    check(apply_delta_patch(good, base, corrupt, verify).error == PatchError::patch_hash_mismatch,
          "corrupt patch bytes accepted");
  }

  // Attacker re-hashes an edited patch but cannot re-sign the descriptor.
  {
    auto evil_ops = ops;
    evil_ops[1].literal[0] ^= 0xFF;
    const auto evil = encode_patch(evil_ops);
    auto forged = good;
    forged.patch_sha256 = bytes_sha256_hex(evil);
    check(apply_delta_patch(forged, base, evil, verify).error == PatchError::bad_signature,
          "unsigned descriptor edit accepted");
  }

  // A signed but hostile patch (registry key compromise drill) still cannot
  // read outside the base or emit a target that fails the signed hash.
  {
    std::vector<PatchOp> oob{{PatchOpKind::copy, base.size() - 4, 16, {}}};
    const auto bad = encode_patch(oob);
    auto d = describe(base, target, bad);
    d.target_size = 16;
    d.registry_signature = sign(delta_patch_signed_text(d));
    check(apply_delta_patch(d, base, bad, verify).error == PatchError::op_out_of_bounds,
          "out-of-bounds copy accepted");

    std::vector<PatchOp> short_output{{PatchOpKind::copy, 0, base.size(), {}}};
    const auto short_bytes = encode_patch(short_output);
    const auto d2 = describe(base, target, short_bytes);
    check(apply_delta_patch(d2, base, short_bytes, verify).error ==
              PatchError::target_size_mismatch,
          "short output accepted");

    auto flipped_target = target;
    flipped_target[10] ^= 1;
    auto d3 = describe(base, flipped_target, patch);
    check(apply_delta_patch(d3, base, patch, verify).error == PatchError::target_hash_mismatch,
          "target hash not enforced");
  }

  // Malformed encodings.
  {
    auto truncated = patch;
    truncated.pop_back();
    check(!decode_patch(truncated), "truncated patch decoded");
    auto trailing = patch;
    trailing.push_back(0);
    check(!decode_patch(trailing), "trailing bytes accepted");
    std::vector<std::uint8_t> bad_tag(std::begin(patch), std::begin(patch) + 13);
    bad_tag[5] = 1;  // op_count = 1
    for (int i = 6; i < 13; ++i) bad_tag[static_cast<std::size_t>(i)] = 0;
    bad_tag.push_back(0x7F);
    check(!decode_patch(bad_tag), "unknown op tag decoded");
    std::vector<std::uint8_t> huge_insert(std::begin(patch), std::begin(patch) + 5);
    for (int i = 0; i < 8; ++i) huge_insert.push_back(i == 0 ? 1 : 0);
    huge_insert.push_back(0x02);
    for (int i = 0; i < 8; ++i) huge_insert.push_back(0xFF);
    check(!decode_patch(huge_insert), "insert length past end decoded");
  }

  check(apply_delta_patch(good, base, patch, SignatureVerifier{}).error ==
            PatchError::bad_signature,
        "missing verifier treated as pass");

  std::cout << "VER-13 WordKey delta patch applies and verifies\n";
}
