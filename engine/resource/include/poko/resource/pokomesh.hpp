#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace poko::resource {

// ENG-19: hand-written "PMES" binary mesh — the seed format AST-04 will
// supersede with quantized/delta-compressed PokoMesh. Little-endian layout:
//
//   offset  size  field
//   0       4     magic "PMES"
//   4       4     u32 version (must be 1)
//   8       4     u32 vertex_count (>0)
//   12      4     u32 index_count  (>0, multiple of 3)
//   16      4     u32 vertex_stride (>=24; v1 reads pos+normal at fixed offsets)
//   20      ..    vertex_count * vertex_stride bytes
//                 per vertex: float3 position @0, float3 normal @12 and, when
//                 the stride is at least 36, a float3 RGB colour @24 in 0..1
//                 (display-referred; a stride of 24..35 carries no colour)
//   ..       ..    index_count * 4 bytes of u32 indices (< vertex_count)
//
// The file size must match the declared layout exactly; every field is
// bounds-checked and index values are validated against vertex_count.
struct PokoMeshVertex {
  float position[3];
  float normal[3];
};

struct PokoMesh {
  std::vector<PokoMeshVertex> vertices;
  std::vector<std::uint32_t> indices;
  // Optional per-vertex colour: empty, or three RGB floats in 0..1 per vertex,
  // in the same order as `vertices`. PMES v1 carries it at stride 36; v2 files
  // never do, so it stays empty for compressed meshes.
  std::vector<float> colors;
};

// AST-04 (demo slice): quantized PMES v2 — the storage the shipping demo
// loads. v1 above stays readable and stays the importer's interchange output;
// v2 is what an asset bundle carries. Little-endian layout:
//
//   offset  size  field
//   0       4     magic "PMES"
//   4       4     u32 version (must be 2)
//   8       4     u32 vertex_count (>0)
//   12      4     u32 index_count  (>0, multiple of 3)
//   16      4     u32 position_bits (12 or 16)
//   20      4     u32 index_bits   (1..32)
//   24      12    float3 bbox_min
//   36      12    float3 bbox_max
//   48      4     u32 reserved (must be 0)
//   52      ..    positions: vertex_count*3*position_bits bits, LSB-first,
//                  x then y then z, each a q in [0, 2^bits-1]
//   ..      ..    normals: vertex_count * 2 x u16 octahedral components
//   ..      ..    indices: index_count*index_bits bits, LSB-first, each the
//                  zigzag of (index - previous index), previous starting at 0
//
// Dequantization is p = bbox_min + q * (bbox_max - bbox_min) / (2^bits - 1);
// an axis with bbox_min == bbox_max stores q = 0. Normals are unit vectors
// recovered from the octahedral projection. At 12-bit positions and 16-bit
// normals a vertex costs 8.5 bytes against glTF's 24, and a mesh with shared
// indices lands at 30-50% of the .glb it was imported from.
//
// The file size must match the declared layout exactly; every field is
// bounds-checked and decoded index values are validated against vertex_count.
constexpr std::uint32_t kPokoMeshPositionBitsDefault = 12;
constexpr std::uint32_t kPokoMeshNormalBits = 16;

// Serializes a mesh as PMES v2 (12-bit positions). Returns an empty vector
// when the mesh cannot be stored: no vertices or indices, an index count that
// is not a multiple of 3, an index outside the vertex list, a non-finite
// position or normal, counts over the format limits, or an encoding that
// would exceed the 64 MiB file cap. Equal input always gives identical bytes.
std::vector<std::uint8_t> serialize_pokomesh_v2(const PokoMesh& mesh);

// AST-04 LOD: deterministic vertex-cluster simplification. Level 0 is the
// mesh as given; each further level halves the cluster resolution per axis
// (16, 8, 4, 2 cells), so detail drops monotonically. A cluster's
// representative is the mean of its members' positions and normals accumulated
// in vertex order, and a triangle whose corners collapse into fewer than three
// distinct clusters is dropped. The chain stops early when a level would keep
// no triangles. Returns an empty vector for input the v2 writer rejects (empty
// mesh, index count not a multiple of 3, out-of-range index, non-finite vertex
// data); `level_count` is clamped to 1..4 and equal input gives identical
// levels.
std::vector<PokoMesh> generate_lods(const PokoMesh& base, std::uint32_t level_count = 4);

// Loads a PMES file. Returns nullptr and fills `error` on any malformed
// input; never throws for bad data (allocation failure aside). Versions 1 and
// 2 are both accepted.
std::unique_ptr<PokoMesh> load_pokomesh(const std::string& path,
                                        std::string* error = nullptr);
// Same parse over an in-memory buffer (used by tests and future streaming).
std::unique_ptr<PokoMesh> parse_pokomesh(const std::uint8_t* data, std::size_t size,
                                         std::string* error = nullptr);

}  // namespace poko::resource
