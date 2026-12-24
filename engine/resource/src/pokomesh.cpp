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

std::unique_ptr<PokoMesh> parse_pokomesh_v2(const std::uint8_t* data, std::size_t size,
                                            std::string* error) {
  const std::uint32_t vcount = read_u32(data + 8);
  const std::uint32_t icount = read_u32(data + 12);
  const std::uint32_t position_bits = read_u32(data + 16);
  const std::uint32_t index_bits = read_u32(data + 20);
  if (vcount == 0 || icount == 0) return fail(error, "empty vertex or index list");
  if (vcount > kMaxVertices || icount > kMaxIndices)
    return fail(error, "vertex or index count exceeds limit");
  if (icount % 3 != 0) return fail(error, "index count is not a multiple of 3");
  if (position_bits != 12 && position_bits != 16)
    return fail(error, "unsupported position bit width");
  if (index_bits == 0 || index_bits > kMaxIndexBits)
    return fail(error, "unsupported index bit width");
  if (read_u32(data + 48) != 0) return fail(error, "reserved field is not zero");
  double lo[3], hi[3];
  for (int c = 0; c < 3; ++c) {
    lo[c] = read_f32(data + 24 + c * 4);
    hi[c] = read_f32(data + 36 + c * 4);
    if (!std::isfinite(lo[c]) || !std::isfinite(hi[c]))
      return fail(error, "non-finite bounding box");
    if (!(hi[c] >= lo[c])) return fail(error, "bounding box maximum below minimum");
  }

  const std::uint64_t position_bytes =
      packed_bytes(static_cast<std::size_t>(vcount) * 3, position_bits);
  const std::uint64_t normal_bytes = static_cast<std::uint64_t>(vcount) * 4;
  const std::uint64_t index_bytes = packed_bytes(icount, index_bits);
  const std::uint64_t expected = kHeaderV2 + position_bytes + normal_bytes + index_bytes;
  if (expected > kMaxFileBytes) return fail(error, "mesh exceeds size limit");
  if (size != expected) return fail(error, "file size does not match declared layout");

  const std::uint8_t* positions = data + kHeaderV2;
  const std::uint8_t* normals = positions + position_bytes;
  const std::uint8_t* indices = normals + normal_bytes;

  auto mesh = std::make_unique<PokoMesh>();
  mesh->vertices.resize(vcount);
  mesh->indices.resize(icount);
  for (std::uint32_t i = 0; i < vcount; ++i) {
    auto& v = mesh->vertices[i];
    for (int c = 0; c < 3; ++c) {
      const std::uint32_t q =
          read_bits(positions, static_cast<std::size_t>(position_bytes),
                    static_cast<std::size_t>(i) * 3 * position_bits + c * position_bits,
                    position_bits);
      v.position[c] = dequantize_component(q, lo[c], hi[c], position_bits);
    }
    oct_decode(read_u16(normals + static_cast<std::size_t>(i) * 4),
               read_u16(normals + static_cast<std::size_t>(i) * 4 + 2), v.normal);
    if (!finite_vec3(v.position) || !finite_vec3(v.normal))
      return fail(error, "non-finite vertex data");
  }
  std::int64_t previous = 0;
  for (std::uint32_t i = 0; i < icount; ++i) {
    const std::uint32_t zz =
        read_bits(indices, static_cast<std::size_t>(index_bytes),
                  static_cast<std::size_t>(i) * index_bits, index_bits);
    const std::int64_t delta = (zz >> 1) ^ -static_cast<std::int64_t>(zz & 1u);
    previous += delta;
    if (previous < 0 || previous >= static_cast<std::int64_t>(vcount))
      return fail(error, "index out of range");
    mesh->indices[i] = static_cast<std::uint32_t>(previous);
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
  if (version == 2) {
    if (size < kHeaderV2) return fail(error, "file too small for PMES v2 header");
    return parse_pokomesh_v2(data, size, error);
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

}  // namespace poko::resource
