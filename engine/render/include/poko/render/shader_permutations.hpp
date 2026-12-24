// ENG-43: shader source options and permutations (spec 23 "Shader pipeline").
// A base shader declares which compile-time options it supports; the registry
// resolves an option set to a variant id and refuses to build past a fixed
// cap, so a careless option matrix cannot explode the shader build.
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <vector>

namespace poko::render {

// One bit per compile-time shader option. The set a shader supports is its
// `#ifdef` surface; options outside it are a build-system bug, not a fallback.
enum class ShaderOption : std::uint32_t {
  fog = 1u << 0,
  alpha_test = 1u << 1,
  skinning = 1u << 2,
  shadows = 1u << 3,
  instancing = 1u << 4,
  vertex_color = 1u << 5,
  normal_map = 1u << 6,
  emissive = 1u << 7,
};

// Cap for one base shader. 8 supported options would allow 256 combinations;
// the build refuses anything past 64 variants instead of compiling them all.
inline constexpr std::size_t kMaxShaderPermutations = 64;

constexpr std::uint32_t option_bit(ShaderOption option) {
  return static_cast<std::uint32_t>(option);
}

constexpr std::uint32_t option_mask(std::initializer_list<ShaderOption> options) {
  std::uint32_t mask = 0;
  for (ShaderOption option : options) mask |= option_bit(option);
  return mask;
}

struct PermutationKey {
  std::uint32_t bits = 0;

  [[nodiscard]] bool has(ShaderOption option) const {
    return (bits & option_bit(option)) != 0;
  }
  [[nodiscard]] bool subset_of(std::uint32_t mask) const {
    return (bits & ~mask) == 0;
  }
  friend bool operator==(PermutationKey a, PermutationKey b) { return a.bits == b.bits; }
  friend bool operator<(PermutationKey a, PermutationKey b) { return a.bits < b.bits; }
};

constexpr PermutationKey make_key(std::initializer_list<ShaderOption> options) {
  return PermutationKey{option_mask(options)};
}

// Resolves keys for one base shader. Variant 0 is always the base (no options)
// and is created up front, so a shader with no permutations still has one
// variant. Ids follow first-request order and are stable for a fixed build.
class ShaderPermutationRegistry {
public:
  explicit ShaderPermutationRegistry(std::uint32_t supported_mask)
      : supported_(supported_mask), keys_{PermutationKey{}} {}

  // A key using an unsupported option is refused: the shader source has no
  // `#ifdef` for it, so compiling it would silently render the wrong path.
  std::size_t resolve(PermutationKey key) {
    if (!key.subset_of(supported_)) {
      throw std::invalid_argument("shader option is not supported by this base shader");
    }
    for (std::size_t i = 0; i < keys_.size(); ++i) {
      if (keys_[i] == key) return i;
    }
    if (keys_.size() >= kMaxShaderPermutations) {
      throw std::runtime_error("permutation explosion rejected");
    }
    keys_.push_back(key);
    return keys_.size() - 1;
  }

  [[nodiscard]] std::size_t variant_count() const { return keys_.size(); }
  [[nodiscard]] std::uint32_t supported_mask() const { return supported_; }

private:
  std::uint32_t supported_ = 0;
  std::vector<PermutationKey> keys_;
};

}  // namespace poko::render
