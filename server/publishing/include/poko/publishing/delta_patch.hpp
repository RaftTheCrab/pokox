// VER-13: client delta patches on R2, keyed by the WordKey pair
// (`r2://poko-games/patches/<from_key>/<to_key>.pkdp`). A patch is a list of
// copy-from-base and insert-literal ops in a small bounds-checked binary
// format. Applying one is all-or-nothing: the registry signature over the
// descriptor, the patch bytes' hash, the base binary's hash, every op's bounds
// and the rebuilt target's size and hash must all check out, otherwise no
// output is produced and the client keeps (or falls back to) the full VER-12
// installer. Never patches a running executable: the output is a new buffer
// the stager writes to a sibling directory (doc 14).
#pragma once

#include "poko/publishing/installer_verify.hpp"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::publishing {

inline constexpr std::uint64_t kMaxPatchTargetBytes = std::uint64_t{1} << 33;  // 8 GiB
inline constexpr std::size_t kMaxPatchOps = 1u << 20;

enum class PatchOpKind : std::uint8_t { copy = 1, insert = 2 };

struct PatchOp {
  PatchOpKind kind{PatchOpKind::copy};
  std::uint64_t offset{0};            // copy: offset into the base
  std::uint64_t length{0};            // copy: bytes to copy
  std::vector<std::uint8_t> literal;  // insert: bytes to emit
};

struct DeltaPatchDescriptor {
  std::string from_word_key;  // 32 lowercase hex
  std::string to_word_key;    // 32 lowercase hex
  std::string base_sha256;
  std::string target_sha256;
  std::uint64_t target_size{0};
  std::string patch_sha256;  // hash of the encoded patch bytes
  std::string registry_signature;
};

enum class PatchError : std::uint8_t {
  none,
  malformed_descriptor,
  bad_signature,
  patch_hash_mismatch,
  malformed_patch,
  base_mismatch,
  op_out_of_bounds,
  target_size_mismatch,
  target_hash_mismatch,
};

[[nodiscard]] inline const char* patch_error_name(PatchError error) {
  switch (error) {
    case PatchError::none: return "none";
    case PatchError::malformed_descriptor: return "malformed_descriptor";
    case PatchError::bad_signature: return "bad_signature";
    case PatchError::patch_hash_mismatch: return "patch_hash_mismatch";
    case PatchError::malformed_patch: return "malformed_patch";
    case PatchError::base_mismatch: return "base_mismatch";
    case PatchError::op_out_of_bounds: return "op_out_of_bounds";
    case PatchError::target_size_mismatch: return "target_size_mismatch";
    case PatchError::target_hash_mismatch: return "target_hash_mismatch";
  }
  return "unknown";
}

[[nodiscard]] inline std::string delta_patch_r2_key(std::string_view from_word_key,
                                                    std::string_view to_word_key) {
  std::string key = "patches/";
  key.append(from_word_key);
  key.push_back('/');
  key.append(to_word_key);
  key.append(".pkdp");
  return key;
}

namespace patch_detail {
inline void put_u64(std::vector<std::uint8_t>& out, std::uint64_t value) {
  for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

[[nodiscard]] inline bool get_u64(std::span<const std::uint8_t> in, std::size_t& at,
                                  std::uint64_t& value) {
  if (at > in.size() || in.size() - at < 8) return false;
  value = 0;
  for (int i = 0; i < 8; ++i) value |= std::uint64_t{in[at + i]} << (8 * i);
  at += 8;
  return true;
}

[[nodiscard]] inline bool lower_hex(std::string_view text, std::size_t size) {
  if (text.size() != size) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

inline constexpr std::uint8_t kMagic[4] = {'P', 'K', 'D', 'P'};
inline constexpr std::uint8_t kVersion = 1;
}  // namespace patch_detail

// Layout: "PKDP" | version u8 | op_count u64 | ops...
//   copy:   0x01 | offset u64 | length u64
//   insert: 0x02 | length u64 | bytes
// All integers little-endian.
[[nodiscard]] inline std::vector<std::uint8_t> encode_patch(const std::vector<PatchOp>& ops) {
  std::vector<std::uint8_t> out(std::begin(patch_detail::kMagic), std::end(patch_detail::kMagic));
  out.push_back(patch_detail::kVersion);
  patch_detail::put_u64(out, ops.size());
  for (const PatchOp& op : ops) {
    out.push_back(static_cast<std::uint8_t>(op.kind));
    if (op.kind == PatchOpKind::copy) {
      patch_detail::put_u64(out, op.offset);
      patch_detail::put_u64(out, op.length);
    } else {
      patch_detail::put_u64(out, op.literal.size());
      out.insert(out.end(), op.literal.begin(), op.literal.end());
    }
  }
  return out;
}

[[nodiscard]] inline std::optional<std::vector<PatchOp>> decode_patch(
    std::span<const std::uint8_t> bytes) {
  if (bytes.size() < 13) return std::nullopt;
  for (std::size_t i = 0; i < 4; ++i) {
    if (bytes[i] != patch_detail::kMagic[i]) return std::nullopt;
  }
  if (bytes[4] != patch_detail::kVersion) return std::nullopt;
  std::size_t at = 5;
  std::uint64_t count = 0;
  if (!patch_detail::get_u64(bytes, at, count) || count > kMaxPatchOps) return std::nullopt;

  std::vector<PatchOp> ops;
  ops.reserve(static_cast<std::size_t>(count));
  for (std::uint64_t i = 0; i < count; ++i) {
    if (at >= bytes.size()) return std::nullopt;
    PatchOp op;
    const std::uint8_t tag = bytes[at++];
    if (tag == static_cast<std::uint8_t>(PatchOpKind::copy)) {
      op.kind = PatchOpKind::copy;
      if (!patch_detail::get_u64(bytes, at, op.offset) ||
          !patch_detail::get_u64(bytes, at, op.length)) {
        return std::nullopt;
      }
    } else if (tag == static_cast<std::uint8_t>(PatchOpKind::insert)) {
      op.kind = PatchOpKind::insert;
      std::uint64_t length = 0;
      if (!patch_detail::get_u64(bytes, at, length)) return std::nullopt;
      if (length > bytes.size() - at) return std::nullopt;
      op.literal.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at),
                        bytes.begin() + static_cast<std::ptrdiff_t>(at + length));
      at += static_cast<std::size_t>(length);
    } else {
      return std::nullopt;
    }
    ops.push_back(std::move(op));
  }
  if (at != bytes.size()) return std::nullopt;  // trailing bytes are not allowed
  return ops;
}

// Deterministic prefix/suffix diff: copy the shared head, insert the changed
// middle, copy the shared tail. Good enough for the publisher's v1 patches;
// the format accepts any op list, so a smarter differ can replace this later
// without touching clients.
[[nodiscard]] inline std::vector<PatchOp> diff_prefix_suffix(
    std::span<const std::uint8_t> base, std::span<const std::uint8_t> target) {
  std::size_t prefix = 0;
  const std::size_t limit = base.size() < target.size() ? base.size() : target.size();
  while (prefix < limit && base[prefix] == target[prefix]) ++prefix;
  std::size_t suffix = 0;
  while (suffix < limit - prefix &&
         base[base.size() - 1 - suffix] == target[target.size() - 1 - suffix]) {
    ++suffix;
  }

  std::vector<PatchOp> ops;
  if (prefix > 0) ops.push_back({PatchOpKind::copy, 0, prefix, {}});
  const std::size_t middle = target.size() - prefix - suffix;
  if (middle > 0) {
    PatchOp insert;
    insert.kind = PatchOpKind::insert;
    insert.literal.assign(target.begin() + static_cast<std::ptrdiff_t>(prefix),
                          target.begin() + static_cast<std::ptrdiff_t>(prefix + middle));
    ops.push_back(std::move(insert));
  }
  if (suffix > 0) ops.push_back({PatchOpKind::copy, base.size() - suffix, suffix, {}});
  return ops;
}

[[nodiscard]] inline bool well_formed(const DeltaPatchDescriptor& d) {
  return patch_detail::lower_hex(d.from_word_key, 32) &&
         patch_detail::lower_hex(d.to_word_key, 32) && d.from_word_key != d.to_word_key &&
         patch_detail::lower_hex(d.base_sha256, 64) &&
         patch_detail::lower_hex(d.target_sha256, 64) &&
         patch_detail::lower_hex(d.patch_sha256, 64) && d.target_size > 0 &&
         d.target_size <= kMaxPatchTargetBytes && !d.registry_signature.empty();
}

[[nodiscard]] inline std::string delta_patch_signed_text(const DeltaPatchDescriptor& d) {
  std::string text = "poko-delta 1\nfrom ";
  text.append(d.from_word_key);
  text.append("\nto ");
  text.append(d.to_word_key);
  text.append("\nbase_sha256 ");
  text.append(d.base_sha256);
  text.append("\ntarget_sha256 ");
  text.append(d.target_sha256);
  text.append("\ntarget_size ");
  text.append(std::to_string(d.target_size));
  text.append("\npatch_sha256 ");
  text.append(d.patch_sha256);
  text.push_back('\n');
  return text;
}

struct PatchApplyResult {
  PatchError error{PatchError::none};
  std::vector<std::uint8_t> target;  // empty unless error == none

  [[nodiscard]] bool ok() const { return error == PatchError::none; }
};

[[nodiscard]] inline PatchApplyResult apply_delta_patch(const DeltaPatchDescriptor& descriptor,
                                                        std::span<const std::uint8_t> base,
                                                        std::span<const std::uint8_t> patch,
                                                        const SignatureVerifier& verifier) {
  if (!well_formed(descriptor)) return {PatchError::malformed_descriptor, {}};
  if (!verifier || !verifier(delta_patch_signed_text(descriptor), descriptor.registry_signature)) {
    return {PatchError::bad_signature, {}};
  }
  if (bytes_sha256_hex(patch) != descriptor.patch_sha256) {
    return {PatchError::patch_hash_mismatch, {}};
  }
  if (bytes_sha256_hex(base) != descriptor.base_sha256) return {PatchError::base_mismatch, {}};

  const auto ops = decode_patch(patch);
  if (!ops) return {PatchError::malformed_patch, {}};

  std::vector<std::uint8_t> out;
  out.reserve(static_cast<std::size_t>(descriptor.target_size));
  for (const PatchOp& op : *ops) {
    const std::uint64_t emit =
        op.kind == PatchOpKind::copy ? op.length : static_cast<std::uint64_t>(op.literal.size());
    if (emit > descriptor.target_size - out.size()) {
      return {PatchError::target_size_mismatch, {}};
    }
    if (op.kind == PatchOpKind::copy) {
      if (op.offset > base.size() || op.length > base.size() - op.offset) {
        return {PatchError::op_out_of_bounds, {}};
      }
      out.insert(out.end(), base.begin() + static_cast<std::ptrdiff_t>(op.offset),
                 base.begin() + static_cast<std::ptrdiff_t>(op.offset + op.length));
    } else {
      out.insert(out.end(), op.literal.begin(), op.literal.end());
    }
  }
  if (out.size() != descriptor.target_size) return {PatchError::target_size_mismatch, {}};
  if (bytes_sha256_hex(out) != descriptor.target_sha256) {
    return {PatchError::target_hash_mismatch, {}};
  }
  return {PatchError::none, std::move(out)};
}

}  // namespace poko::publishing
