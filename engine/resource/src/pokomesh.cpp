#include "poko/resource/pokomesh.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace poko::resource {
namespace {

constexpr std::size_t kHeaderSize = 20;
constexpr std::size_t kVertexBytes = 24;  // float3 pos + float3 normal
constexpr std::size_t kMaxFileBytes = 64ull * 1024 * 1024;
constexpr std::uint32_t kMaxVertices = 4u * 1024 * 1024;
constexpr std::uint32_t kMaxIndices = 16u * 1024 * 1024;
constexpr std::uint32_t kMaxMaterialCount = 65535;

std::unique_ptr<PokoMesh> fail(std::string* error, const char* message) {
  if (error) *error = message;
  return nullptr;
}

std::uint32_t read_u32(const std::uint8_t* p) {
  std::uint32_t v;
  std::memcpy(&v, p, sizeof(v));
  return v;  // little-endian hosts are the supported target
}

float read_f32(const std::uint8_t* p) {
  float v;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

bool finite_vec3(const float* v) {
  return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

// ---- PMES v2 helpers -------------------------------------------------------

constexpr std::size_t kHeaderV2 = 52;
constexpr std::uint32_t kMaxIndexBits = 32;

void put_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
  out.push_back(static_cast<std::uint8_t>(v >> 8));
}

std::uint16_t read_u16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

// LSB-first bit packing shared by the position and index streams.
class BitPacker {
 public:
  void put(std::uint32_t value, std::uint32_t width) {
    acc_ |= static_cast<std::uint64_t>(value) << used_;
    used_ += width;
    while (used_ >= 8) {
      out_.push_back(static_cast<std::uint8_t>(acc_ & 0xFF));
      acc_ >>= 8;
      used_ -= 8;
    }
  }
  void flush() {
    if (used_ > 0) out_.push_back(static_cast<std::uint8_t>(acc_ & 0xFF));
    acc_ = 0;
    used_ = 0;
  }
  std::vector<std::uint8_t> take() {
    flush();
    return std::move(out_);
  }

 private:
  std::uint64_t acc_ = 0;
  std::uint32_t used_ = 0;
  std::vector<std::uint8_t> out_;
};

// Reads `width` (1..32) bits at `bitpos`; out-of-range bytes read as zero so
// the caller's exact-size check is the only bounds gate.
std::uint32_t read_bits(const std::uint8_t* data, std::size_t size, std::size_t bitpos,
                        std::uint32_t width) {
  const std::size_t byte = bitpos >> 3;
  const std::uint32_t shift = static_cast<std::uint32_t>(bitpos & 7);
  std::uint64_t raw = 0;
  for (std::size_t i = 0; i < 5; ++i)
    if (byte + i < size) raw |= static_cast<std::uint64_t>(data[byte + i]) << (8 * i);
  const std::uint64_t mask = width >= 32 ? 0xFFFFFFFFull : ((1ull << width) - 1);
  return static_cast<std::uint32_t>((raw >> shift) & mask);
}

std::size_t packed_bytes(std::size_t count, std::uint32_t width) {
  return (count * width + 7) / 8;
}

std::uint32_t quantize_component(float value, double lo, double hi, std::uint32_t bits) {
  if (!(hi > lo)) return 0;
  const double maxq = static_cast<double>((1ull << bits) - 1);
  double t = (static_cast<double>(value) - lo) / (hi - lo);
  if (!std::isfinite(t)) return 0;
  if (t < 0.0) t = 0.0;
  if (t > 1.0) t = 1.0;
  return static_cast<std::uint32_t>(std::llround(t * maxq));
}

float dequantize_component(std::uint32_t q, double lo, double hi, std::uint32_t bits) {
  if (!(hi > lo)) return static_cast<float>(lo);
  const double step = (hi - lo) / static_cast<double>((1ull << bits) - 1);
  return static_cast<float>(lo + static_cast<double>(q) * step);
}

std::uint16_t oct_quantize(double v) {
  double t = v * 0.5 + 0.5;
  if (t < 0.0) t = 0.0;
  if (t > 1.0) t = 1.0;
  return static_cast<std::uint16_t>(std::llround(t * 65535.0));
}

// Octahedral projection of a unit vector onto two [0,1] components.
void oct_encode(const float* n, std::uint16_t out[2]) {
  double x = n[0], y = n[1], z = n[2];
  const double len = std::sqrt(x * x + y * y + z * z);
  if (!(len > 0.0) || !std::isfinite(len)) {
    x = 0.0;
    y = 0.0;
    z = 1.0;
  } else {
    x /= len;
    y /= len;
    z /= len;
  }
  const double f = std::fabs(x) + std::fabs(y) + std::fabs(z);
  double px = x / f, py = y / f;
  if (z < 0.0) {
    const double sx = x >= 0.0 ? 1.0 : -1.0;
    const double sy = y >= 0.0 ? 1.0 : -1.0;
    const double nx = (1.0 - std::fabs(py)) * sx;
    const double ny = (1.0 - std::fabs(px)) * sy;
    px = nx;
    py = ny;
  }
  out[0] = oct_quantize(px);
  out[1] = oct_quantize(py);
}

void oct_decode(std::uint16_t s, std::uint16_t t, float* out) {
  double x = static_cast<double>(s) / 65535.0 * 2.0 - 1.0;
  double y = static_cast<double>(t) / 65535.0 * 2.0 - 1.0;
  const double z = 1.0 - (std::fabs(x) + std::fabs(y));
  if (z < 0.0) {
    const double sx = x >= 0.0 ? 1.0 : -1.0;
    const double sy = y >= 0.0 ? 1.0 : -1.0;
    const double nx = (1.0 - std::fabs(y)) * sx;
    const double ny = (1.0 - std::fabs(x)) * sy;
    x = nx;
    y = ny;
  }
  const double len = std::sqrt(x * x + y * y + z * z);
  if (!(len > 0.0) || !std::isfinite(len)) {
    out[0] = 0.f;
    out[1] = 0.f;
    out[2] = 1.f;
    return;
  }
  out[0] = static_cast<float>(x / len);
  out[1] = static_cast<float>(y / len);
  out[2] = static_cast<float>(z / len);
}

// IEEE-754 binary16 encoding: round-to-nearest-even, finite values beyond
// +-65504 saturate to +-65504; returns false for non-finite input.
bool float_to_half(float value, std::uint16_t* out) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  const std::uint32_t sign = (bits >> 16) & 0x8000u;
  const std::uint32_t biased = (bits >> 23) & 0xFFu;
  const std::uint32_t mantissa = bits & 0x7FFFFFu;
  if (biased == 0xFFu) return false;
  if (biased == 0) {  // zero or float subnormal: both round to zero
    *out = static_cast<std::uint16_t>(sign);
    return true;
  }
  const std::int32_t exponent = static_cast<std::int32_t>(biased) - 127;
  if (exponent >= 16) {
    *out = static_cast<std::uint16_t>(sign | 0x7BFFu);
    return true;
  }
  if (exponent >= -14) {
    std::uint32_t exp = static_cast<std::uint32_t>(exponent + 15);
    std::uint32_t m = mantissa >> 13;
    const std::uint32_t rest = mantissa & 0x1FFFu;
    if (rest > 0x1000u || (rest == 0x1000u && (m & 1u))) ++m;
    if (m == 0x800u) {
      m = 0;
      ++exp;
    }
    if (exp >= 31u) {  // mantissa rounding carried into the infinity exponent
      *out = static_cast<std::uint16_t>(sign | 0x7BFFu);
      return true;
    }
    *out = static_cast<std::uint16_t>(sign | (exp << 10) | m);
    return true;
  }
  // Subnormal half range, or underflow to a signed zero.
  const std::int32_t shift = -(exponent + 1);
  if (shift >= 32) {
    *out = static_cast<std::uint16_t>(sign);
    return true;
  }
  const std::uint32_t full = 0x800000u | mantissa;
  std::uint32_t k = full >> shift;
  const std::uint32_t rest = full & ((1u << shift) - 1u);
  const std::uint32_t halfway = 1u << (shift - 1);
  if (rest > halfway || (rest == halfway && (k & 1u))) ++k;
  if (k >= 1024u)
    *out = static_cast<std::uint16_t>(sign | (1u << 10));
  else
    *out = static_cast<std::uint16_t>(sign | k);
  return true;
}

float half_to_float(std::uint16_t h) {
  const std::uint32_t sign = static_cast<std::uint32_t>(h & 0x8000u) << 16;
  const std::uint32_t exp = (h >> 10) & 0x1Fu;
  const std::uint32_t man = h & 0x3FFu;
  std::uint32_t bits = 0;
  if (exp == 0) {
    if (man == 0) {
      bits = sign;
    } else {
      std::uint32_t e = 0;
      std::uint32_t m = man;
      while ((m & 0x400u) == 0) {
        m <<= 1;
        ++e;
      }
      bits = sign | ((127u - 14u - e) << 23) | ((m & 0x3FFu) << 13);
    }
  } else if (exp == 31) {
    bits = sign | 0x7F800000u | (man << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (man << 13);
  }
  float out;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

// Header fields shared by PMES v2 and v3.
struct PmesSharedHeader {
  std::uint32_t vcount = 0;
  std::uint32_t icount = 0;
  std::uint32_t position_bits = 0;
  std::uint32_t index_bits = 0;
  double lo[3] = {};
  double hi[3] = {};
  std::uint64_t position_bytes = 0;
  std::uint64_t normal_bytes = 0;
  std::uint64_t index_bytes = 0;
};

bool read_pmes_shared_header(const std::uint8_t* data, std::string* error,
                             PmesSharedHeader& h) {
  h.vcount = read_u32(data + 8);
  h.icount = read_u32(data + 12);
  h.position_bits = read_u32(data + 16);
  h.index_bits = read_u32(data + 20);
  if (h.vcount == 0 || h.icount == 0) {
    fail(error, "empty vertex or index list");
    return false;
  }
  if (h.vcount > kMaxVertices || h.icount > kMaxIndices) {
    fail(error, "vertex or index count exceeds limit");
    return false;
  }
  if (h.icount % 3 != 0) {
    fail(error, "index count is not a multiple of 3");
    return false;
  }
  if (h.position_bits != 12 && h.position_bits != 16) {
    fail(error, "unsupported position bit width");
    return false;
  }
  if (h.index_bits == 0 || h.index_bits > kMaxIndexBits) {
    fail(error, "unsupported index bit width");
    return false;
  }
  if (read_u32(data + 48) != 0) {
    fail(error, "reserved field is not zero");
    return false;
  }
  for (int c = 0; c < 3; ++c) {
    h.lo[c] = read_f32(data + 24 + c * 4);
    h.hi[c] = read_f32(data + 36 + c * 4);
    if (!std::isfinite(h.lo[c]) || !std::isfinite(h.hi[c])) {
      fail(error, "non-finite bounding box");
      return false;
    }
    if (!(h.hi[c] >= h.lo[c])) {
      fail(error, "bounding box maximum below minimum");
      return false;
    }
  }
  h.position_bytes = packed_bytes(static_cast<std::size_t>(h.vcount) * 3, h.position_bits);
  h.normal_bytes = static_cast<std::uint64_t>(h.vcount) * 4;
  h.index_bytes = packed_bytes(h.icount, h.index_bits);
  return true;
}

// Decodes the position/normal/index streams shared by v2 and v3; uvs,
// materials and triangle_materials stay empty for the caller to fill.
std::unique_ptr<PokoMesh> decode_pmes_shared(const PmesSharedHeader& h,
                                             const std::uint8_t* positions,
                                             const std::uint8_t* normals,
                                             const std::uint8_t* indices,
                                             std::string* error) {
  auto mesh = std::make_unique<PokoMesh>();
  mesh->vertices.resize(h.vcount);
  mesh->indices.resize(h.icount);
  for (std::uint32_t i = 0; i < h.vcount; ++i) {
    auto& v = mesh->vertices[i];
    for (int c = 0; c < 3; ++c) {
      const std::uint32_t q =
          read_bits(positions, static_cast<std::size_t>(h.position_bytes),
                    static_cast<std::size_t>(i) * 3 * h.position_bits + c * h.position_bits,
                    h.position_bits);
      v.position[c] = dequantize_component(q, h.lo[c], h.hi[c], h.position_bits);
    }
    oct_decode(read_u16(normals + static_cast<std::size_t>(i) * 4),
               read_u16(normals + static_cast<std::size_t>(i) * 4 + 2), v.normal);
    if (!finite_vec3(v.position) || !finite_vec3(v.normal)) {
      fail(error, "non-finite vertex data");
      return nullptr;
    }
  }
  std::int64_t previous = 0;
  for (std::uint32_t i = 0; i < h.icount; ++i) {
    const std::uint32_t zz =
        read_bits(indices, static_cast<std::size_t>(h.index_bytes),
                  static_cast<std::size_t>(i) * h.index_bits, h.index_bits);
    const std::int64_t delta = (zz >> 1) ^ -static_cast<std::int64_t>(zz & 1u);
    previous += delta;
    if (previous < 0 || previous >= static_cast<std::int64_t>(h.vcount)) {
      fail(error, "index out of range");
      return nullptr;
    }
    mesh->indices[i] = static_cast<std::uint32_t>(previous);
  }
  return mesh;
}

std::unique_ptr<PokoMesh> parse_pokomesh_v2(const std::uint8_t* data, std::size_t size,
                                            std::string* error) {
  PmesSharedHeader h;
  if (!read_pmes_shared_header(data, error, h)) return nullptr;
  const std::uint64_t expected =
      kHeaderV2 + h.position_bytes + h.normal_bytes + h.index_bytes;
  if (expected > kMaxFileBytes) return fail(error, "mesh exceeds size limit");
  if (size != expected) return fail(error, "file size does not match declared layout");
  const std::uint8_t* positions = data + kHeaderV2;
  const std::uint8_t* normals = positions + h.position_bytes;
  const std::uint8_t* indices = normals + h.normal_bytes;
  return decode_pmes_shared(h, positions, normals, indices, error);
}

std::unique_ptr<PokoMesh> parse_pokomesh_v3(const std::uint8_t* data, std::size_t size,
                                            std::string* error) {
  PmesSharedHeader h;
  if (!read_pmes_shared_header(data, error, h)) return nullptr;
  const std::uint64_t uv_bytes = static_cast<std::uint64_t>(h.vcount) * 4;
  const std::uint64_t material_count_offset =
      kHeaderV2 + h.position_bytes + h.normal_bytes + uv_bytes + h.index_bytes;
  const std::uint64_t fixed_bytes = material_count_offset + 4;
  if (fixed_bytes > kMaxFileBytes) return fail(error, "mesh exceeds size limit");
  if (size < fixed_bytes) return fail(error, "file size does not match declared layout");
  const std::uint32_t mcount = read_u32(data + material_count_offset);
  if (mcount > kMaxMaterialCount) return fail(error, "material count exceeds limit");
  const std::uint64_t tri_bytes = mcount > 0 ? static_cast<std::uint64_t>(h.icount / 3) * 2 : 0;
  const std::uint64_t expected = fixed_bytes + static_cast<std::uint64_t>(mcount) * 6 + tri_bytes;
  if (expected > kMaxFileBytes) return fail(error, "mesh exceeds size limit");
  if (size != expected) return fail(error, "file size does not match declared layout");

  const std::uint8_t* positions = data + kHeaderV2;
  const std::uint8_t* normals = positions + h.position_bytes;
  const std::uint8_t* uvs = normals + h.normal_bytes;
  const std::uint8_t* indices = uvs + uv_bytes;
  auto mesh = decode_pmes_shared(h, positions, normals, indices, error);
  if (!mesh) return nullptr;
  mesh->uvs.resize(static_cast<std::size_t>(h.vcount) * 2);
  for (std::uint32_t i = 0; i < h.vcount; ++i) {
    const float u = half_to_float(read_u16(uvs + static_cast<std::size_t>(i) * 4));
    const float v = half_to_float(read_u16(uvs + static_cast<std::size_t>(i) * 4 + 2));
    if (!std::isfinite(u) || !std::isfinite(v))
      return fail(error, "non-finite vertex uv");
    mesh->uvs[static_cast<std::size_t>(i) * 2] = u;
    mesh->uvs[static_cast<std::size_t>(i) * 2 + 1] = v;
  }
  if (mcount > 0) {
    const std::uint8_t* material_data = data + fixed_bytes;
    mesh->materials.resize(mcount);
    for (std::uint32_t i = 0; i < mcount; ++i) {
      const std::uint8_t* m = material_data + static_cast<std::size_t>(i) * 6;
      PokoMaterial& material = mesh->materials[i];
      for (int c = 0; c < 4; ++c)
        material.base_color[c] = static_cast<float>(m[c]) / 255.f;
      material.roughness = static_cast<float>(m[4]) / 255.f;
      material.metallic = static_cast<float>(m[5]) / 255.f;
    }
    const std::uint8_t* tri_data = material_data + static_cast<std::size_t>(mcount) * 6;
    const std::size_t triangles = h.icount / 3;
    mesh->triangle_materials.resize(triangles);
    for (std::size_t t = 0; t < triangles; ++t) {
      const std::uint16_t index = read_u16(tri_data + t * 2);
      if (index >= mcount) return fail(error, "triangle material index out of range");
      mesh->triangle_materials[t] = index;
    }
  }
  return mesh;
}

}  // namespace

std::unique_ptr<PokoMesh> parse_pokomesh(const std::uint8_t* data, std::size_t size,
                                         std::string* error) {
  if (error) error->clear();
  if (!data || size < kHeaderSize) return fail(error, "file too small for PMES header");
  static constexpr std::array<std::uint8_t, 4> kMagic{'P', 'M', 'E', 'S'};
  if (std::memcmp(data, kMagic.data(), kMagic.size()) != 0)
    return fail(error, "bad magic (expected PMES)");
  const std::uint32_t version = read_u32(data + 4);
  if (version == 2 || version == 3) {
    if (size < kHeaderV2) return fail(error, "file too small for PMES v2 header");
    return version == 2 ? parse_pokomesh_v2(data, size, error)
                        : parse_pokomesh_v3(data, size, error);
  }
  if (version != 1) return fail(error, "unsupported PMES version");
  const std::uint32_t vcount = read_u32(data + 8);
  const std::uint32_t icount = read_u32(data + 12);
  const std::uint32_t stride = read_u32(data + 16);
  if (vcount == 0 || icount == 0)
    return fail(error, "empty vertex or index list");
  if (vcount > kMaxVertices || icount > kMaxIndices)
    return fail(error, "vertex or index count exceeds limit");
  if (icount % 3 != 0) return fail(error, "index count is not a multiple of 3");
  if (stride < kVertexBytes)
    return fail(error, "vertex stride below position+normal size");

  const std::uint64_t vertex_bytes =
      static_cast<std::uint64_t>(vcount) * stride;
  const std::uint64_t index_bytes = static_cast<std::uint64_t>(icount) * 4;
  const std::uint64_t expected = kHeaderSize + vertex_bytes + index_bytes;
  if (expected > kMaxFileBytes) return fail(error, "mesh exceeds size limit");
  if (size != expected)
    return fail(error, "file size does not match declared layout");

  auto mesh = std::make_unique<PokoMesh>();
  mesh->vertices.resize(vcount);
  mesh->indices.resize(icount);
  const bool has_color = stride >= kVertexBytes + 12;
  if (has_color) mesh->colors.resize(static_cast<std::size_t>(vcount) * 3);
  const std::uint8_t* vp = data + kHeaderSize;
  for (std::uint32_t i = 0; i < vcount; ++i) {
    auto& v = mesh->vertices[i];
    for (int c = 0; c < 3; ++c) {
      v.position[c] = read_f32(vp + c * 4);
      v.normal[c] = read_f32(vp + kVertexBytes / 2 + c * 4);
    }
    if (!finite_vec3(v.position) || !finite_vec3(v.normal))
      return fail(error, "non-finite vertex data");
    if (has_color) {
      for (int c = 0; c < 3; ++c) {
        const float value = read_f32(vp + kVertexBytes + c * 4);
        if (!std::isfinite(value)) return fail(error, "non-finite vertex colour");
        mesh->colors[static_cast<std::size_t>(i) * 3 + c] = std::clamp(value, 0.0f, 1.0f);
      }
    }
    vp += stride;
  }
  const std::uint8_t* ip = vp;
  for (std::uint32_t i = 0; i < icount; ++i) {
    const std::uint32_t index = read_u32(ip + i * 4);
    if (index >= vcount) return fail(error, "index out of range");
    mesh->indices[i] = index;
  }
  return mesh;
}

std::vector<std::uint8_t> serialize_pokomesh_v2(const PokoMesh& mesh) {
  const std::size_t vcount = mesh.vertices.size();
  const std::size_t icount = mesh.indices.size();
  if (vcount == 0 || icount == 0) return {};
  if (icount % 3 != 0) return {};
  if (vcount > kMaxVertices || icount > kMaxIndices) return {};

  double lo[3], hi[3];
  for (int c = 0; c < 3; ++c) lo[c] = hi[c] = mesh.vertices[0].position[c];
  for (const PokoMeshVertex& v : mesh.vertices) {
    if (!finite_vec3(v.position) || !finite_vec3(v.normal)) return {};
    for (int c = 0; c < 3; ++c) {
      lo[c] = std::min(lo[c], static_cast<double>(v.position[c]));
      hi[c] = std::max(hi[c], static_cast<double>(v.position[c]));
    }
  }
  for (std::uint32_t index : mesh.indices)
    if (index >= vcount) return {};

  const auto zigzag = [](std::int64_t delta) {
    const std::uint64_t mag =
        static_cast<std::uint64_t>(delta < 0 ? -delta : delta);
    return static_cast<std::uint32_t>((mag << 1) - (delta < 0 ? 1ull : 0ull));
  };
  std::uint32_t max_zigzag = 0;
  {
    std::int64_t previous = 0;
    for (std::uint32_t index : mesh.indices) {
      max_zigzag = std::max(max_zigzag, zigzag(static_cast<std::int64_t>(index) - previous));
      previous = index;
    }
  }
  std::uint32_t index_bits = 1;
  while (index_bits < kMaxIndexBits && (max_zigzag >> index_bits) != 0) ++index_bits;

  const std::uint32_t position_bits = kPokoMeshPositionBitsDefault;
  const std::uint64_t position_bytes = packed_bytes(vcount * 3, position_bits);
  const std::uint64_t normal_bytes = static_cast<std::uint64_t>(vcount) * 4;
  const std::uint64_t index_bytes = packed_bytes(icount, index_bits);
  const std::uint64_t total = kHeaderV2 + position_bytes + normal_bytes + index_bytes;
  if (total > kMaxFileBytes) return {};

  std::vector<std::uint8_t> out;
  out.reserve(static_cast<std::size_t>(total));
  const auto put32 = [&out](std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
  };
  const auto putf = [&put32](float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    put32(u);
  };
  out.insert(out.end(), {'P', 'M', 'E', 'S'});
  put32(2);
  put32(static_cast<std::uint32_t>(vcount));
  put32(static_cast<std::uint32_t>(icount));
  put32(position_bits);
  put32(index_bits);
  for (int c = 0; c < 3; ++c) putf(static_cast<float>(lo[c]));
  for (int c = 0; c < 3; ++c) putf(static_cast<float>(hi[c]));
  put32(0);

  BitPacker positions;
  for (const PokoMeshVertex& v : mesh.vertices)
    for (int c = 0; c < 3; ++c)
      positions.put(quantize_component(v.position[c], lo[c], hi[c], position_bits),
                    position_bits);
  auto position_stream = positions.take();
  if (position_stream.size() != position_bytes) return {};
  out.insert(out.end(), position_stream.begin(), position_stream.end());

  for (const PokoMeshVertex& v : mesh.vertices) {
    std::uint16_t oct[2];
    oct_encode(v.normal, oct);
    put_u16(out, oct[0]);
    put_u16(out, oct[1]);
  }

  BitPacker indices;
  std::int64_t previous = 0;
  for (std::uint32_t index : mesh.indices) {
    indices.put(zigzag(static_cast<std::int64_t>(index) - previous), index_bits);
    previous = index;
  }
  auto index_stream = indices.take();
  if (index_stream.size() != index_bytes) return {};
  out.insert(out.end(), index_stream.begin(), index_stream.end());
  if (out.size() != total) return {};
  return out;
}

std::vector<std::uint8_t> serialize_pokomesh_v3(const PokoMesh& mesh) {
  const std::size_t vcount = mesh.vertices.size();
  const std::size_t icount = mesh.indices.size();
  if (vcount == 0 || icount == 0) return {};
  if (icount % 3 != 0) return {};
  if (vcount > kMaxVertices || icount > kMaxIndices) return {};
  const std::size_t mcount = mesh.materials.size();
  if (mcount > kMaxMaterialCount) return {};
  if (!mesh.uvs.empty() && mesh.uvs.size() != vcount * 2) return {};
  for (float uv : mesh.uvs)
    if (!std::isfinite(uv)) return {};
  for (const PokoMaterial& material : mesh.materials) {
    for (float c : material.base_color)
      if (!std::isfinite(c) || c < 0.f || c > 1.f) return {};
    if (!std::isfinite(material.roughness) || material.roughness < 0.f ||
        material.roughness > 1.f)
      return {};
    if (!std::isfinite(material.metallic) || material.metallic < 0.f || material.metallic > 1.f)
      return {};
  }
  if (!mesh.triangle_materials.empty()) {
    if (mcount == 0 || mesh.triangle_materials.size() != icount / 3) return {};
    for (std::uint16_t index : mesh.triangle_materials)
      if (index >= mcount) return {};
  }

  double lo[3], hi[3];
  for (int c = 0; c < 3; ++c) lo[c] = hi[c] = mesh.vertices[0].position[c];
  for (const PokoMeshVertex& v : mesh.vertices) {
    if (!finite_vec3(v.position) || !finite_vec3(v.normal)) return {};
    for (int c = 0; c < 3; ++c) {
      lo[c] = std::min(lo[c], static_cast<double>(v.position[c]));
      hi[c] = std::max(hi[c], static_cast<double>(v.position[c]));
    }
  }
  for (std::uint32_t index : mesh.indices)
    if (index >= vcount) return {};

  const auto zigzag = [](std::int64_t delta) {
    const std::uint64_t mag =
        static_cast<std::uint64_t>(delta < 0 ? -delta : delta);
    return static_cast<std::uint32_t>((mag << 1) - (delta < 0 ? 1ull : 0ull));
  };
  std::uint32_t max_zigzag = 0;
  {
    std::int64_t previous = 0;
    for (std::uint32_t index : mesh.indices) {
      max_zigzag = std::max(max_zigzag, zigzag(static_cast<std::int64_t>(index) - previous));
      previous = index;
    }
  }
  std::uint32_t index_bits = 1;
  while (index_bits < kMaxIndexBits && (max_zigzag >> index_bits) != 0) ++index_bits;

  const std::uint32_t position_bits = kPokoMeshPositionBitsDefault;
  const std::uint64_t position_bytes = packed_bytes(vcount * 3, position_bits);
  const std::uint64_t normal_bytes = static_cast<std::uint64_t>(vcount) * 4;
  const std::uint64_t uv_bytes = static_cast<std::uint64_t>(vcount) * 4;
  const std::uint64_t index_bytes = packed_bytes(icount, index_bits);
  const std::uint64_t tri_bytes = mcount > 0 ? static_cast<std::uint64_t>(icount / 3) * 2 : 0;
  const std::uint64_t total = kHeaderV2 + position_bytes + normal_bytes + uv_bytes +
                              index_bytes + 4 + static_cast<std::uint64_t>(mcount) * 6 + tri_bytes;
  if (total > kMaxFileBytes) return {};

  std::vector<std::uint8_t> out;
  out.reserve(static_cast<std::size_t>(total));
  const auto put32 = [&out](std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
  };
  const auto putf = [&put32](float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    put32(u);
  };
  out.insert(out.end(), {'P', 'M', 'E', 'S'});
  put32(3);
  put32(static_cast<std::uint32_t>(vcount));
  put32(static_cast<std::uint32_t>(icount));
  put32(position_bits);
  put32(index_bits);
  for (int c = 0; c < 3; ++c) putf(static_cast<float>(lo[c]));
  for (int c = 0; c < 3; ++c) putf(static_cast<float>(hi[c]));
  put32(0);

  BitPacker positions;
  for (const PokoMeshVertex& v : mesh.vertices)
    for (int c = 0; c < 3; ++c)
      positions.put(quantize_component(v.position[c], lo[c], hi[c], position_bits),
                    position_bits);
  auto position_stream = positions.take();
  if (position_stream.size() != position_bytes) return {};
  out.insert(out.end(), position_stream.begin(), position_stream.end());

  for (const PokoMeshVertex& v : mesh.vertices) {
    std::uint16_t oct[2];
    oct_encode(v.normal, oct);
    put_u16(out, oct[0]);
    put_u16(out, oct[1]);
  }

  for (std::size_t i = 0; i < vcount; ++i) {
    std::uint16_t u = 0, v = 0;
    if (!mesh.uvs.empty()) {
      float_to_half(mesh.uvs[i * 2], &u);
      float_to_half(mesh.uvs[i * 2 + 1], &v);
    }
    put_u16(out, u);
    put_u16(out, v);
  }

  BitPacker indices;
  std::int64_t previous = 0;
  for (std::uint32_t index : mesh.indices) {
    indices.put(zigzag(static_cast<std::int64_t>(index) - previous), index_bits);
    previous = index;
  }
  auto index_stream = indices.take();
  if (index_stream.size() != index_bytes) return {};
  out.insert(out.end(), index_stream.begin(), index_stream.end());

  put32(static_cast<std::uint32_t>(mcount));
  const auto unit_to_u8 = [](float value) {
    return static_cast<std::uint8_t>(std::lround(static_cast<double>(value) * 255.0));
  };
  for (const PokoMaterial& material : mesh.materials) {
    for (int c = 0; c < 4; ++c) out.push_back(unit_to_u8(material.base_color[c]));
    out.push_back(unit_to_u8(material.roughness));
    out.push_back(unit_to_u8(material.metallic));
  }
  if (mcount > 0) {
    for (std::size_t t = 0; t < icount / 3; ++t)
      put_u16(out, mesh.triangle_materials.empty() ? std::uint16_t{0} : mesh.triangle_materials[t]);
  }
  if (out.size() != total) return {};
  return out;
}

std::vector<PokoMesh> generate_lods(const PokoMesh& base, std::uint32_t level_count) {
  const std::size_t vcount = base.vertices.size();
  const std::size_t icount = base.indices.size();
  if (vcount == 0 || icount == 0 || icount % 3 != 0) return {};
  for (std::uint32_t index : base.indices)
    if (index >= vcount) return {};
  for (const PokoMeshVertex& v : base.vertices)
    if (!finite_vec3(v.position) || !finite_vec3(v.normal)) return {};
  if (level_count == 0) level_count = 1;
  if (level_count > 4) level_count = 4;

  double lo[3], hi[3];
  for (int c = 0; c < 3; ++c) lo[c] = hi[c] = base.vertices[0].position[c];
  for (const PokoMeshVertex& v : base.vertices)
    for (int c = 0; c < 3; ++c) {
      lo[c] = std::min(lo[c], static_cast<double>(v.position[c]));
      hi[c] = std::max(hi[c], static_cast<double>(v.position[c]));
    }

  std::vector<PokoMesh> levels;
  levels.push_back(base);
  std::uint32_t resolution = 16;
  for (std::uint32_t level = 1; level < level_count; ++level) {
    const std::uint32_t res = resolution > 2 ? resolution : 2;
    struct Cell {
      double px = 0.0, py = 0.0, pz = 0.0;
      double nx = 0.0, ny = 0.0, nz = 0.0;
      std::uint32_t members = 0;
    };
    std::vector<Cell> cells;
    std::vector<std::uint32_t> remap(vcount, 0);
    std::unordered_map<std::uint64_t, std::uint32_t> lookup;
    lookup.reserve(vcount);
    for (std::size_t i = 0; i < vcount; ++i) {
      const PokoMeshVertex& v = base.vertices[i];
      std::uint32_t coord[3] = {0, 0, 0};
      for (int c = 0; c < 3; ++c) {
        const double span = hi[c] - lo[c];
        double t = span > 0.0 ? (static_cast<double>(v.position[c]) - lo[c]) / span : 0.0;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        coord[c] = static_cast<std::uint32_t>(t * res);
        if (coord[c] >= res) coord[c] = res - 1;
      }
      const std::uint64_t key =
          (static_cast<std::uint64_t>(coord[0]) * res + coord[1]) * res + coord[2];
      std::uint32_t slot = 0;
      const auto found = lookup.find(key);
      if (found == lookup.end()) {
        slot = static_cast<std::uint32_t>(cells.size());
        lookup.emplace(key, slot);
        cells.emplace_back();
      } else {
        slot = found->second;
      }
      Cell& cell = cells[slot];
      cell.px += v.position[0];
      cell.py += v.position[1];
      cell.pz += v.position[2];
      cell.nx += v.normal[0];
      cell.ny += v.normal[1];
      cell.nz += v.normal[2];
      ++cell.members;
      remap[i] = slot;
    }

    PokoMesh lod;
    lod.vertices.resize(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i) {
      const Cell& cell = cells[i];
      const double inv = 1.0 / static_cast<double>(cell.members);
      PokoMeshVertex& out = lod.vertices[i];
      out.position[0] = static_cast<float>(cell.px * inv);
      out.position[1] = static_cast<float>(cell.py * inv);
      out.position[2] = static_cast<float>(cell.pz * inv);
      const double nx = cell.nx, ny = cell.ny, nz = cell.nz;
      const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
      if (len > 0.0 && std::isfinite(len)) {
        out.normal[0] = static_cast<float>(nx / len);
        out.normal[1] = static_cast<float>(ny / len);
        out.normal[2] = static_cast<float>(nz / len);
      } else {
        out.normal[0] = 0.f;
        out.normal[1] = 0.f;
        out.normal[2] = 1.f;
      }
    }
    for (std::size_t t = 0; t + 2 < icount; t += 3) {
      const std::uint32_t a = remap[base.indices[t]];
      const std::uint32_t b = remap[base.indices[t + 1]];
      const std::uint32_t c = remap[base.indices[t + 2]];
      if (a == b || b == c || a == c) continue;
      lod.indices.push_back(a);
      lod.indices.push_back(b);
      lod.indices.push_back(c);
    }
    if (lod.indices.empty()) break;
    levels.push_back(std::move(lod));
    resolution = res > 2 ? res / 2 : 2;
  }
  return levels;
}

std::unique_ptr<PokoMesh> load_pokomesh(const std::string& path, std::string* error) {
  if (error) error->clear();
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) return fail(error, "cannot open file");
  const auto end = file.tellg();
  if (end <= 0 || static_cast<std::uint64_t>(end) > kMaxFileBytes)
    return fail(error, "file missing or too large");
  std::vector<std::uint8_t> data(static_cast<std::size_t>(end));
  file.seekg(0);
  if (!file.read(reinterpret_cast<char*>(data.data()), end))
    return fail(error, "failed to read file");
  return parse_pokomesh(data.data(), data.size(), error);
}

float pokomesh_bounding_radius(const PokoMesh& mesh) noexcept {
  float radius = 0.0f;
  for (const PokoMeshVertex& vertex : mesh.vertices) {
    const float length_sq = vertex.position[0] * vertex.position[0] +
                            vertex.position[1] * vertex.position[1] +
                            vertex.position[2] * vertex.position[2];
    if (std::isfinite(length_sq)) radius = std::max(radius, std::sqrt(length_sq));
  }
  return radius;
}

}  // namespace poko::resource
