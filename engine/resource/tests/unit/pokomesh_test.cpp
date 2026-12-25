// ENG-19: PMES binary mesh loader accept/reject coverage.
// AST-01: glTF 2.0 binary import, determinism and .meta sidecar coverage.
#include "poko/resource/gltf_import.hpp"
#include "poko/resource/pokomesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::uint8_t>(x >> (8 * i)));
}
void putf(std::vector<std::uint8_t>& v, float f) {
  std::uint32_t u;
  static_assert(sizeof(u) == sizeof(f));
  std::memcpy(&u, &f, 4);
  put32(v, u);
}

// One triangle: 3 verts (pos+normal), 3 indices, stride 24.
std::vector<std::uint8_t> make_pmes(std::uint32_t version = 1,
                                    std::uint32_t stride = 24,
                                    std::uint32_t bad_index = 0xffffffff) {
  std::vector<std::uint8_t> v;
  v.insert(v.end(), {'P','M','E','S'});
  put32(v, version); put32(v, 3); put32(v, 3); put32(v, stride);
  const float pos[3][3] = {{-0.5f,-0.5f,0.f},{0.5f,-0.5f,0.f},{0.f,0.5f,0.f}};
  for (int i = 0; i < 3; ++i) {
    for (float f : pos[i]) putf(v, f);
    putf(v, 0.f); putf(v, 0.f); putf(v, 1.f);  // +z normal
  }
  put32(v, 0); put32(v, 1); put32(v, bad_index == 0xffffffff ? 2 : bad_index);
  return v;
}

void write(const std::filesystem::path& p, const std::vector<std::uint8_t>& d) {
  std::ofstream f(p, std::ios::binary);
  f.write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size()));
}
}  // namespace

int main() {
  namespace fs = std::filesystem;
  const auto dir = fs::temp_directory_path() / "pokox_pomes_test";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);

  {
    write(dir / "tri.pmes", make_pmes());
    std::string error;
    auto mesh = poko::resource::load_pokomesh((dir / "tri.pmes").string(), &error);
    CHECK(mesh && error.empty());
    CHECK(mesh && mesh->vertices.size() == 3 && mesh->indices.size() == 3);
    CHECK(mesh && mesh->vertices[2].position[1] == 0.5f);
    CHECK(mesh && mesh->vertices[0].normal[2] == 1.f);
    CHECK(mesh && mesh->indices[2] == 2);
    // In-memory parse path.
    const auto bytes = make_pmes();
    auto parsed = poko::resource::parse_pokomesh(bytes.data(), bytes.size());
    CHECK(parsed && parsed->vertices.size() == 3);
    // R3: real per-mesh bounds are the largest vertex distance from the origin.
    if (parsed) {
      const float radius = poko::resource::pokomesh_bounding_radius(*parsed);
      CHECK(std::abs(radius - 0.70710678f) < 1e-5f);
    }
    poko::resource::PokoMesh empty;
    CHECK(poko::resource::pokomesh_bounding_radius(empty) == 0.0f);
  }
  {
    // Bad magic.
    auto bad = make_pmes(); bad[0] = 'X';
    write(dir / "bad_magic.pmes", bad);
    CHECK(!poko::resource::load_pokomesh((dir / "bad_magic.pmes").string()));
  }
  {
    // Unsupported version.
    write(dir / "bad_ver.pmes", make_pmes(3));
    CHECK(!poko::resource::load_pokomesh((dir / "bad_ver.pmes").string()));
  }
  {
    // Stride below pos+normal.
    write(dir / "bad_stride.pmes", make_pmes(1, 16));
    CHECK(!poko::resource::load_pokomesh((dir / "bad_stride.pmes").string()));
  }
  {
    // Index out of range.
    write(dir / "bad_index.pmes", make_pmes(1, 24, 7));
    CHECK(!poko::resource::load_pokomesh((dir / "bad_index.pmes").string()));
  }
  {
    // Truncated file.
    auto trunc = make_pmes(); trunc.resize(trunc.size() - 4);
    write(dir / "trunc.pmes", trunc);
    CHECK(!poko::resource::load_pokomesh((dir / "trunc.pmes").string()));
  }
  {
    // Non-finite vertex data.
    auto nan = make_pmes();
    // First vertex x position -> NaN.
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    std::uint32_t u; std::memcpy(&u, &qnan, 4);
    for (int i = 0; i < 4; ++i) nan[20 + i] = static_cast<std::uint8_t>(u >> (8 * i));
    write(dir / "nan.pmes", nan);
    CHECK(!poko::resource::load_pokomesh((dir / "nan.pmes").string()));
  }
  {
    CHECK(!poko::resource::load_pokomesh((dir / "missing.pmes").string()));
    CHECK(!poko::resource::parse_pokomesh(nullptr, 0));
    const std::uint8_t tiny[8] = {};
    CHECK(!poko::resource::parse_pokomesh(tiny, sizeof(tiny)));
  }

  // AST-01: glTF 2.0 binary (.glb) import, PMES serialization and .meta.
  {
    const auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
    auto make_bin = [](bool with_normals, std::uint16_t i0, std::uint16_t i1, std::uint16_t i2) {
      std::vector<std::uint8_t> bin;
      const float positions[3][3] = {
          {-0.5f, -0.5f, 0.0f}, {0.5f, -0.5f, 0.0f}, {0.0f, 0.5f, 0.0f}};
      for (const auto& p : positions)
        for (float f : p) putf(bin, f);
      if (with_normals)
        for (int i = 0; i < 3; ++i) {
          putf(bin, 0.0f);
          putf(bin, 0.0f);
          putf(bin, 1.0f);
        }
      for (std::uint16_t v : {i0, i1, i2}) {
        bin.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bin.push_back(static_cast<std::uint8_t>(v >> 8));
      }
      return bin;
    };
    const auto make_glb = [](const std::string& json, const std::vector<std::uint8_t>& bin) {
      std::vector<std::uint8_t> body;
      std::string padded = json;
      while (padded.size() % 4 != 0) padded.push_back(' ');
      std::vector<std::uint8_t> padded_bin = bin;
      while (padded_bin.size() % 4 != 0) padded_bin.push_back(0);
      put32(body, static_cast<std::uint32_t>(padded.size()));
      put32(body, 0x4E4F534Au);
      body.insert(body.end(), padded.begin(), padded.end());
      if (!padded_bin.empty()) {
        put32(body, static_cast<std::uint32_t>(padded_bin.size()));
        put32(body, 0x004E4942u);
        body.insert(body.end(), padded_bin.begin(), padded_bin.end());
      }
      std::vector<std::uint8_t> glb;
      glb.insert(glb.end(), {'g', 'l', 'T', 'F'});
      put32(glb, 2);
      put32(glb, static_cast<std::uint32_t>(12 + body.size()));
      glb.insert(glb.end(), body.begin(), body.end());
      return glb;
    };
    const std::string json_normals = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":78}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},{"buffer":0,"byteOffset":72,"byteLength":6}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1},"indices":2}]}],"nodes":[{"mesh":0,"translation":[1,2,3]}]})";
    const std::string json_flat = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":48}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}]})";
    std::string error;
    {
      // Normals + node translation: positions move, normals stay unit length.
      const auto glb = make_glb(json_normals, make_bin(true, 0, 1, 2));
      poko::resource::GltfImportStats stats;
      auto mesh = poko::resource::import_glb(glb.data(), glb.size(), &error, &stats);
      CHECK(mesh != nullptr);
      CHECK(mesh && mesh->vertices.size() == 3 && mesh->indices.size() == 3);
      CHECK(mesh && near(mesh->vertices[0].position[0], 0.5f));
      CHECK(mesh && near(mesh->vertices[0].position[1], 1.5f));
      CHECK(mesh && near(mesh->vertices[0].position[2], 3.0f));
      CHECK(mesh && near(mesh->vertices[0].normal[2], 1.0f));
      CHECK(mesh && mesh->indices[2] == 2);
      CHECK(stats.primitive_count == 1 && stats.triangle_count == 1 && stats.mesh_count == 1);
      if (mesh) {
        const auto bytes = poko::resource::serialize_pokomesh(*mesh);
        auto reparsed = poko::resource::parse_pokomesh(bytes.data(), bytes.size(), &error);
        CHECK(reparsed && reparsed->vertices.size() == 3 && reparsed->indices[1] == 1);
        auto again = poko::resource::import_glb(glb.data(), glb.size(), &error);
        CHECK(again && poko::resource::serialize_pokomesh(*again) == bytes);
      }
      poko::resource::AssetMeta meta;
      meta.source_name = "tri.glb";
      meta.source_bytes = glb.size();
      meta.source_fnv64 = poko::resource::fnv1a64(glb.data(), glb.size());
      meta.vertex_count = 3;
      meta.index_count = 3;
      meta.triangle_count = 1;
      CHECK(poko::resource::write_meta((dir / "tri.glb.meta").string(), meta, &error));
      poko::resource::AssetMeta back;
      CHECK(poko::resource::read_meta((dir / "tri.glb.meta").string(), &back, &error));
      CHECK(back.source_name == "tri.glb" && back.source_fnv64 == meta.source_fnv64);
      CHECK(back.vertex_count == 3 && back.index_count == 3 && back.triangle_count == 1);
      CHECK(poko::resource::serialize_meta(meta) == poko::resource::serialize_meta(back));
    }
    {
      // Missing NORMAL: computed +z; load_glb reads the same data from disk.
      const auto glb = make_glb(json_flat, make_bin(false, 0, 1, 2));
      write(dir / "flat.glb", glb);
      auto mesh = poko::resource::load_glb((dir / "flat.glb").string(), &error);
      CHECK(mesh && mesh->vertices.size() == 3);
      CHECK(mesh && near(mesh->vertices[0].normal[2], 1.0f));
      CHECK(mesh && near(mesh->vertices[0].position[0], -0.5f));
    }
    {
      // Node `matrix`: uniform scale 2 is applied to positions.
      const std::string json_matrix = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":78}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},{"buffer":0,"byteOffset":72,"byteLength":6}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1},"indices":2}]}],"nodes":[{"mesh":0,"matrix":[2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,1]}]})";
      const auto matrix_glb = make_glb(json_matrix, make_bin(true, 0, 1, 2));
      auto mesh = poko::resource::import_glb(matrix_glb.data(), matrix_glb.size());
      CHECK(mesh != nullptr);
      CHECK(mesh && near(mesh->vertices[1].position[0], 1.0f));
    }
    {
      // Rejections: bad index, points mode, container and schema errors.
      const auto out_of_range = make_glb(json_flat, make_bin(false, 0, 1, 7));
      CHECK(!poko::resource::import_glb(out_of_range.data(), out_of_range.size(), &error));
      CHECK(!error.empty());
      const std::string json_points = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":48}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":0}]}]})";
      poko::resource::GltfImportStats skipped;
      const auto points = make_glb(json_points, make_bin(false, 0, 1, 2));
      CHECK(!poko::resource::import_glb(points.data(), points.size(), &error, &skipped));
      CHECK(skipped.skipped_primitives == 1);
      const auto good = make_glb(json_normals, make_bin(true, 0, 1, 2));
      auto bad_magic = good;
      bad_magic[0] = 'X';
      CHECK(!poko::resource::import_glb(bad_magic.data(), bad_magic.size(), &error));
      auto bad_version = good;
      bad_version[4] = 1;
      CHECK(!poko::resource::import_glb(bad_version.data(), bad_version.size(), &error));
      auto truncated = good;
      truncated.resize(truncated.size() - 4);
      CHECK(!poko::resource::import_glb(truncated.data(), truncated.size(), &error));
      auto bad_length = good;
      bad_length[8] = 0;
      CHECK(!poko::resource::import_glb(bad_length.data(), bad_length.size(), &error));
      CHECK(!poko::resource::import_glb(nullptr, 0));
      const auto no_mesh = make_glb(R"({"asset":{"version":"2.0"},"meshes":[]})", {});
      CHECK(!poko::resource::import_glb(no_mesh.data(), no_mesh.size(), &error));
      const auto old_asset =
          make_glb(R"({"asset":{"version":"1.0"},"meshes":[{"primitives":[]}]})", {});
      CHECK(!poko::resource::import_glb(old_asset.data(), old_asset.size(), &error));
      const auto bad_accessor = make_glb(
          R"({"asset":{"version":"2.0"},"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],"accessors":[],"meshes":[{"primitives":[{"attributes":{"POSITION":5}}]}]})",
          make_bin(false, 0, 1, 2));
      CHECK(!poko::resource::import_glb(bad_accessor.data(), bad_accessor.size(), &error));
      // A meta file that is not an ast-01 v1 sidecar is rejected.
      write(dir / "stale.meta", std::vector<std::uint8_t>{'{', '}'});
      poko::resource::AssetMeta stale;
      CHECK(!poko::resource::read_meta((dir / "stale.meta").string(), &stale, &error));
    }
  }

  // AST-04 (asset slice): the real Poko character export, not a synthetic
  // fixture. The whole scene is merged (body + face) so the counts match
  // assets/characters/Poko.md: 2224 triangles on a 5.25-stud R6 rig.
#if defined(POKO_POKO_GLB_PATH)
  {
    std::string error;
    poko::resource::GltfImportStats stats;
    auto pko = poko::resource::load_glb_scene(POKO_POKO_GLB_PATH, &error, &stats);
    std::printf("Poko.glb: meshes=%u prims=%u skipped=%u tris=%u verts=%zu\n",
                stats.mesh_count, stats.primitive_count, stats.skipped_primitives,
                stats.triangle_count, pko ? pko->vertices.size() : std::size_t{0});
    CHECK(pko && error.empty());
    if (pko) {
      CHECK(stats.skipped_primitives == 0u);
      CHECK(stats.mesh_count == 2u);     // Poko_Body, Poko_Face
      CHECK(stats.primitive_count == 2u);
      CHECK(stats.triangle_count == 2224u);  // scripts/verify_poko.py
      CHECK(pko->indices.size() == 3u * 2224u);
      float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
      for (const auto& v : pko->vertices) {
        for (int a = 0; a < 3; ++a) {
          lo[a] = std::min(lo[a], v.position[a]);
          hi[a] = std::max(hi[a], v.position[a]);
        }
      }
      std::printf("Poko.glb bbox x=[%.3f %.3f] y=[%.3f %.3f] z=[%.3f %.3f]\n",
                  lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
      // R6 proportions as authored in Blender (Poko.md): feet on the ground,
      // 5.25 studs tall, arms spanning four studs, 1.25 deep.
      CHECK(std::fabs(lo[1]) < 1e-3f);
      CHECK(std::fabs(hi[1] - 5.25f) < 1e-3f);
      CHECK(std::fabs(lo[0] + 2.0f) < 1e-3f && std::fabs(hi[0] - 2.0f) < 1e-3f);
      CHECK(std::fabs(lo[2] + 0.625f) < 1e-3f);
      // The face decal sits a hair proud of the head's front plane (0.627).
      CHECK(hi[2] > 0.625f && hi[2] < 0.64f);

      // The single-mesh entry point still imports the body alone.
      poko::resource::GltfImportStats body_stats;
      auto body = poko::resource::load_glb(POKO_POKO_GLB_PATH, &error, &body_stats, 0);
      CHECK(body && body_stats.triangle_count == 1832u);
      CHECK(body && body->indices.size() + 3u * (2224u - 1832u) == pko->indices.size());

      const auto pmx = poko::resource::serialize_pokomesh_v2(*pko);
      CHECK(!pmx.empty());
      // Same bytes in, same mesh out: the merge walk must not depend on
      // iteration order that varies between runs.
      auto again = poko::resource::load_glb_scene(POKO_POKO_GLB_PATH, &error, &stats);
      CHECK(again && poko::resource::serialize_pokomesh_v2(*again) == pmx);
      if (again) {
        CHECK(again->vertices.size() == pko->vertices.size());
        CHECK(again->indices == pko->indices);
      }

      const auto glb_bytes = std::filesystem::file_size(POKO_POKO_GLB_PATH);
      const double per_vertex = static_cast<double>(pmx.size()) / static_cast<double>(pko->vertices.size());
      std::printf("Poko.pmes: %zu bytes, %.2f B/vertex, %.1f%% of the %llu-byte glb\n",
                  pmx.size(), per_vertex, 100.0 * static_cast<double>(pmx.size()) /
                  static_cast<double>(std::max<std::uint64_t>(glb_bytes, 1)),
                  static_cast<unsigned long long>(glb_bytes));
      // Layout budget, not a guess: 12-bit positions (4.5 B) + 16-bit normals
      // (4 B) per vertex, at most 2 B per index, plus the fixed header.
      const std::uint64_t budget =
          static_cast<std::uint64_t>(pko->vertices.size()) * 9u +
          static_cast<std::uint64_t>(pko->indices.size()) * 2u + 64u;
      CHECK(static_cast<std::uint64_t>(pmx.size()) <= budget);
      CHECK(static_cast<std::uint64_t>(pmx.size()) < static_cast<std::uint64_t>(glb_bytes));

      auto back = poko::resource::parse_pokomesh(pmx.data(), pmx.size(), &error);
      CHECK(back && back->vertices.size() == pko->vertices.size());
      CHECK(back && back->indices == pko->indices);
      if (back) {
        float worst = 0.f;
        float extent = 0.f;
        for (int a = 0; a < 3; ++a) extent = std::max(extent, hi[a] - lo[a]);
        for (std::size_t i = 0; i < back->vertices.size(); ++i) {
          for (int a = 0; a < 3; ++a) {
            worst = std::max(worst, std::fabs(back->vertices[i].position[a] - pko->vertices[i].position[a]));
          }
        }
        std::printf("Poko.pmes round trip: max position error %.5f\n", worst);
        // Dequantization is bbox_min + q * extent / 4095, so one step is the
        // most any stored coordinate can move.
        CHECK(worst <= extent / 4095.f + 1e-6f);
      }

#if defined(POKO_POKO_PMES_PATH)
      // The runtime asset the engine actually loads (pokox_cube --mesh, scene
      // mesh assets) must be the bytes this importer produces — otherwise the
      // shipped Poko.pmes is stale against the Blender export.
      std::ifstream shipped(POKO_POKO_PMES_PATH, std::ios::binary);
      CHECK(shipped.good());
      if (shipped) {
        std::vector<std::uint8_t> on_disk((std::istreambuf_iterator<char>(shipped)),
                                          std::istreambuf_iterator<char>());
        CHECK(on_disk == pmx);
        auto runtime = poko::resource::load_pokomesh(POKO_POKO_PMES_PATH, &error);
        CHECK(runtime && runtime->vertices.size() == pko->vertices.size());
        CHECK(runtime && runtime->indices == pko->indices);
      }
#endif
    }
  }
#endif

  // AST-04 (demo slice): quantized PMES v2.
  {
    const int side = 32;
    poko::resource::PokoMesh grid;
    for (int y = 0; y < side; ++y) {
      for (int x = 0; x < side; ++x) {
        poko::resource::PokoMeshVertex v{};
        v.position[0] = x / (side - 1.f) * 2.f - 1.f;
        v.position[1] = y / (side - 1.f) * 2.f - 1.f;
        v.position[2] = static_cast<float>(x * 7 % 5) * 0.1f;
        const float nx = x - (side - 1) * 0.5f;
        const float ny = y - (side - 1) * 0.5f;
        const float len = std::sqrt(nx * nx + ny * ny + 400.f);
        v.normal[0] = nx / len;
        v.normal[1] = ny / len;
        v.normal[2] = 20.f / len;
        grid.vertices.push_back(v);
      }
    }
    for (int y = 0; y + 1 < side; ++y) {
      for (int x = 0; x + 1 < side; ++x) {
        const std::uint32_t v00 = static_cast<std::uint32_t>(y * side + x);
        const std::uint32_t v01 = v00 + side;
        grid.indices.insert(grid.indices.end(), {v00, v01, v01 + 1, v00, v01 + 1, v00 + 1});
      }
    }

    const auto stored = poko::resource::serialize_pokomesh_v2(grid);
    CHECK(!stored.empty());

    std::string error;
    auto roundtrip = poko::resource::parse_pokomesh(stored.data(), stored.size(), &error);
    CHECK(roundtrip != nullptr);
    CHECK(error.empty());
    CHECK(roundtrip && roundtrip->vertices.size() == grid.vertices.size());
    CHECK(roundtrip && roundtrip->indices == grid.indices);
    float worst_position = 0.f;
    float worst_normal_dot = 1.f;
    if (roundtrip && roundtrip->vertices.size() == grid.vertices.size()) {
      for (std::size_t i = 0; i < grid.vertices.size(); ++i) {
        const auto& a = roundtrip->vertices[i];
        const auto& b = grid.vertices[i];
        for (int c = 0; c < 3; ++c)
          worst_position = std::max(worst_position, std::fabs(a.position[c] - b.position[c]));
        float dot = 0.f;
        for (int c = 0; c < 3; ++c) dot += a.normal[c] * b.normal[c];
        worst_normal_dot = std::min(worst_normal_dot, dot);
      }
    }
    // 12-bit positions over a 2-unit range: half a step is ~2.4e-4.
    CHECK(worst_position < 1e-3f);
    CHECK(worst_normal_dot > 0.9999f);
    // Same input, same bytes.
    CHECK(poko::resource::serialize_pokomesh_v2(grid) == stored);

    // Acceptance: 30-50% of the .glb the mesh was imported from.
    {
      const std::size_t pos_bytes = grid.vertices.size() * 12;
      const std::size_t norm_bytes = grid.vertices.size() * 12;
      const std::size_t idx_bytes = grid.indices.size() * 2;
      std::vector<std::uint8_t> bin;
      for (const auto& v : grid.vertices)
        for (int c = 0; c < 3; ++c) putf(bin, v.position[c]);
      for (const auto& v : grid.vertices)
        for (int c = 0; c < 3; ++c) putf(bin, v.normal[c]);
      for (std::uint32_t index : grid.indices) {
        bin.push_back(static_cast<std::uint8_t>(index & 0xFF));
        bin.push_back(static_cast<std::uint8_t>(index >> 8));
      }
      const std::string json =
          R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":)" + std::to_string(bin.size()) +
          R"(}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":)" + std::to_string(pos_bytes) +
          R"(},{"buffer":0,"byteOffset":)" + std::to_string(pos_bytes) + R"(,"byteLength":)" +
          std::to_string(norm_bytes) + R"(},{"buffer":0,"byteOffset":)" +
          std::to_string(pos_bytes + norm_bytes) + R"(,"byteLength":)" + std::to_string(idx_bytes) +
          R"(}],"accessors":[{"bufferView":0,"componentType":5126,"count":)" +
          std::to_string(grid.vertices.size()) +
          R"(,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":)" +
          std::to_string(grid.vertices.size()) +
          R"(,"type":"VEC3"},{"bufferView":2,"componentType":5123,"count":)" +
          std::to_string(grid.indices.size()) +
          R"(,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1},"indices":2}]}]})";
      std::vector<std::uint8_t> body;
      std::string padded = json;
      while (padded.size() % 4 != 0) padded.push_back(' ');
      std::vector<std::uint8_t> padded_bin = bin;
      while (padded_bin.size() % 4 != 0) padded_bin.push_back(0);
      put32(body, static_cast<std::uint32_t>(padded.size()));
      put32(body, 0x4E4F534Au);
      body.insert(body.end(), padded.begin(), padded.end());
      put32(body, static_cast<std::uint32_t>(padded_bin.size()));
      put32(body, 0x004E4942u);
      body.insert(body.end(), padded_bin.begin(), padded_bin.end());
      std::vector<std::uint8_t> glb;
      glb.insert(glb.end(), {'g', 'l', 'T', 'F'});
      put32(glb, 2);
      put32(glb, static_cast<std::uint32_t>(12 + body.size()));
      glb.insert(glb.end(), body.begin(), body.end());

      poko::resource::GltfImportStats stats;
      auto imported = poko::resource::import_glb(glb.data(), glb.size(), &error, &stats);
      CHECK(imported != nullptr);
      CHECK(stats.triangle_count == grid.indices.size() / 3);
      if (imported) {
        const auto compact = poko::resource::serialize_pokomesh_v2(*imported);
        CHECK(!compact.empty());
        const double ratio =
            static_cast<double>(compact.size()) / static_cast<double>(glb.size());
        CHECK(ratio >= 0.30 && ratio <= 0.50);
        const auto back = poko::resource::parse_pokomesh(compact.data(), compact.size(), &error);
        CHECK(back && back->indices == imported->indices);
      }
    }

    // Octahedral normals: the six axis directions survive.
    {
      poko::resource::PokoMesh dirs;
      const float normals[6][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1},
                                   {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}};
      for (int i = 0; i < 6; ++i) {
        poko::resource::PokoMeshVertex v{};
        v.position[0] = static_cast<float>(i);
        for (int c = 0; c < 3; ++c) v.normal[c] = normals[i][c];
        dirs.vertices.push_back(v);
      }
      for (int i = 0; i < 6; ++i) {
        dirs.indices.push_back(static_cast<std::uint32_t>(i));
        dirs.indices.push_back(static_cast<std::uint32_t>((i + 1) % 6));
        dirs.indices.push_back(static_cast<std::uint32_t>((i + 2) % 6));
      }
      const auto packed = poko::resource::serialize_pokomesh_v2(dirs);
      CHECK(!packed.empty());
      const auto back = poko::resource::parse_pokomesh(packed.data(), packed.size(), &error);
      CHECK(back && back->vertices.size() == 6);
      if (back && back->vertices.size() == 6) {
        for (int i = 0; i < 6; ++i) {
          float dot = 0.f;
          for (int c = 0; c < 3; ++c) dot += back->vertices[i].normal[c] * normals[i][c];
          CHECK(dot > 0.9999f);
        }
      }
    }

    // Writer rejections.
    {
      CHECK(poko::resource::serialize_pokomesh_v2(poko::resource::PokoMesh{}).empty());
      auto odd = grid;
      odd.indices.resize(4);
      CHECK(poko::resource::serialize_pokomesh_v2(odd).empty());
      auto bad_index = grid;
      bad_index.indices[0] = static_cast<std::uint32_t>(grid.vertices.size());
      CHECK(poko::resource::serialize_pokomesh_v2(bad_index).empty());
      auto nan = grid;
      nan.vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
      CHECK(poko::resource::serialize_pokomesh_v2(nan).empty());
      auto nan_normal = grid;
      nan_normal.vertices[0].normal[1] = std::numeric_limits<float>::infinity();
      CHECK(poko::resource::serialize_pokomesh_v2(nan_normal).empty());
    }

    // LOD chain: level 0 is the base mesh, detail falls monotonically, the
    // chain is deterministic, and every level survives the v2 round-trip.
    {
      const auto lods = poko::resource::generate_lods(grid, 4);
      CHECK(lods.size() >= 2 && lods.size() <= 4);
      CHECK(lods.front().vertices.size() == grid.vertices.size());
      CHECK(lods.front().indices == grid.indices);
      for (std::size_t level = 1; level < lods.size(); ++level) {
        CHECK(lods[level].vertices.size() < lods[level - 1].vertices.size());
        CHECK(lods[level].indices.size() < lods[level - 1].indices.size());
        for (std::size_t t = 0; t + 2 < lods[level].indices.size(); t += 3) {
          const std::uint32_t a = lods[level].indices[t];
          const std::uint32_t b = lods[level].indices[t + 1];
          const std::uint32_t c = lods[level].indices[t + 2];
          CHECK(a != b && b != c && a != c);
          CHECK(a < lods[level].vertices.size() && b < lods[level].vertices.size() &&
                c < lods[level].vertices.size());
        }
        const auto stored_level = poko::resource::serialize_pokomesh_v2(lods[level]);
        CHECK(!stored_level.empty());
        const auto back =
            poko::resource::parse_pokomesh(stored_level.data(), stored_level.size(), &error);
        CHECK(back && back->indices == lods[level].indices);
      }
      const auto again = poko::resource::generate_lods(grid, 4);
      CHECK(again.size() == lods.size());
      for (std::size_t i = 0; i < again.size() && i < lods.size(); ++i)
        CHECK(again[i].indices == lods[i].indices);
      CHECK(poko::resource::generate_lods(grid, 1).size() == 1);
      CHECK(poko::resource::generate_lods(poko::resource::PokoMesh{}).empty());
      auto odd = grid;
      odd.indices.resize(4);
      CHECK(poko::resource::generate_lods(odd).empty());
    }

    // Reader rejections on a hand-built 3-vertex blob, so each field can be
    // broken on its own.
    {
      const auto write_bits = [](std::vector<std::uint8_t>& out,
                                 const std::vector<std::pair<std::uint32_t, int>>& values) {
        std::uint64_t acc = 0;
        int used = 0;
        for (const auto& [value, width] : values) {
          acc |= static_cast<std::uint64_t>(value) << used;
          used += width;
          while (used >= 8) {
            out.push_back(static_cast<std::uint8_t>(acc & 0xFF));
            acc >>= 8;
            used -= 8;
          }
        }
        if (used > 0) out.push_back(static_cast<std::uint8_t>(acc & 0xFF));
      };
      const auto make_v2 = [&write_bits](std::uint32_t position_bits, std::uint32_t index_bits,
                                         std::uint32_t reserved,
                                         const std::vector<std::uint32_t>& zigzags) {
        std::vector<std::uint8_t> out;
        out.insert(out.end(), {'P', 'M', 'E', 'S'});
        put32(out, 2);
        put32(out, 3);
        put32(out, static_cast<std::uint32_t>(zigzags.size()));
        put32(out, position_bits);
        put32(out, index_bits);
        for (int c = 0; c < 3; ++c) putf(out, -1.f);
        for (int c = 0; c < 3; ++c) putf(out, 1.f);
        put32(out, reserved);
        const std::uint32_t q[9] = {0, 0, 0, 4095, 0, 0, 0, 4095, 0};
        std::vector<std::pair<std::uint32_t, int>> bits;
        for (int i = 0; i < 9; ++i) bits.push_back({q[i], static_cast<int>(position_bits)});
        write_bits(out, bits);
        for (int i = 0; i < 3; ++i) {
          out.push_back(0);
          out.push_back(0x80);
          out.push_back(0);
          out.push_back(0x80);
        }
        std::vector<std::pair<std::uint32_t, int>> idx;
        for (std::uint32_t z : zigzags) idx.push_back({z, static_cast<int>(index_bits)});
        write_bits(out, idx);
        return out;
      };

      const auto good = make_v2(12, 3, 0, {0, 2, 2});
      const auto ok = poko::resource::parse_pokomesh(good.data(), good.size(), &error);
      CHECK(ok && ok->indices.size() == 3 && ok->indices[0] == 0 && ok->indices[2] == 2);
      CHECK(!poko::resource::parse_pokomesh(good.data(), good.size() - 1, &error));
      CHECK(!error.empty());
      // zigzag 0, 2, 4 is index 0, 1, 3: the last one is out of range.
      const auto bad_index = make_v2(12, 3, 0, {0, 2, 4});
      CHECK(!poko::resource::parse_pokomesh(bad_index.data(), bad_index.size(), &error));
      const auto bad_pos_bits = make_v2(13, 3, 0, {0, 2, 4});
      CHECK(!poko::resource::parse_pokomesh(bad_pos_bits.data(), bad_pos_bits.size(), &error));
      const auto zero_bits = make_v2(12, 0, 0, {0, 2, 4});
      CHECK(!poko::resource::parse_pokomesh(zero_bits.data(), zero_bits.size(), &error));
      const auto wide_bits = make_v2(12, 33, 0, {0, 2, 4});
      CHECK(!poko::resource::parse_pokomesh(wide_bits.data(), wide_bits.size(), &error));
      const auto reserved = make_v2(12, 3, 1, {0, 2, 4});
      CHECK(!poko::resource::parse_pokomesh(reserved.data(), reserved.size(), &error));
      std::uint32_t bits_of;
      const float neg_two = -2.f;
      std::memcpy(&bits_of, &neg_two, 4);
      auto inverted = good;
      for (int i = 0; i < 4; ++i) inverted[36 + i] = static_cast<std::uint8_t>(bits_of >> (8 * i));
      CHECK(!poko::resource::parse_pokomesh(inverted.data(), inverted.size(), &error));
      const float qnan = std::numeric_limits<float>::quiet_NaN();
      std::memcpy(&bits_of, &qnan, 4);
      auto non_finite = good;
      for (int i = 0; i < 4; ++i) non_finite[24 + i] = static_cast<std::uint8_t>(bits_of >> (8 * i));
      CHECK(!poko::resource::parse_pokomesh(non_finite.data(), non_finite.size(), &error));
    }
  }

  {
    // R2: PMES v3 — UVs, the material table and per-triangle material indices
    // round-trip; v2 files stay readable and leave the v3 fields empty.
    namespace res = poko::resource;
    const auto quad = []() {
      res::PokoMesh mesh;
      const float pos[4][3] = {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {1.f, 1.f, 0.f}, {0.f, 1.f, 0.f}};
      for (int i = 0; i < 4; ++i) {
        res::PokoMeshVertex v{};
        for (int c = 0; c < 3; ++c) v.position[c] = pos[i][c];
        v.normal[0] = 0.f; v.normal[1] = 0.f; v.normal[2] = 1.f;
        mesh.vertices.push_back(v);
      }
      mesh.indices = {0, 1, 2, 0, 2, 3};
      mesh.uvs = {0.f, 0.f, 2.5f, 0.f, 2.5f, 1.5f, 0.f, 1.5f};
      res::PokoMaterial a;
      a.base_color[0] = 0.8f; a.base_color[1] = 0.4f; a.base_color[2] = 0.2f; a.base_color[3] = 1.f;
      a.roughness = 0.25f; a.metallic = 0.75f;
      res::PokoMaterial b;
      mesh.materials = {a, b};
      mesh.triangle_materials = {0, 1};
      return mesh;
    };

    std::string error;
    const res::PokoMesh source = quad();
    const auto stored = res::serialize_pokomesh_v3(source);
    CHECK(!stored.empty());
    CHECK(stored.size() >= 52 && stored[4] == 3 && stored[5] == 0 && stored[6] == 0 && stored[7] == 0);
    CHECK(res::serialize_pokomesh_v3(source) == stored);
    auto back = res::parse_pokomesh(stored.data(), stored.size(), &error);
    CHECK(back != nullptr);
    CHECK(error.empty());
    if (back) {
      CHECK(back->vertices.size() == 4 && back->indices == source.indices);
      CHECK(back->colors.empty());
      CHECK(back->uvs.size() == 8);
      for (std::size_t i = 0; i < back->uvs.size() && i < source.uvs.size(); ++i)
        CHECK(std::fabs(back->uvs[i] - source.uvs[i]) <=
              2e-3f * std::max(1.f, std::fabs(source.uvs[i])));
      CHECK(back->materials.size() == 2);
      if (back->materials.size() == 2) {
        for (int c = 0; c < 4; ++c)
          CHECK(std::fabs(back->materials[0].base_color[c] - source.materials[0].base_color[c]) <=
                1.f / 255.f);
        CHECK(std::fabs(back->materials[0].roughness - 0.25f) <= 1.f / 255.f);
        CHECK(std::fabs(back->materials[0].metallic - 0.75f) <= 1.f / 255.f);
        CHECK(back->materials[1].base_color[0] == 1.f && back->materials[1].roughness == 1.f &&
              back->materials[1].metallic == 0.f);
      }
      const std::vector<std::uint16_t> expected_materials = {0, 1};
      CHECK(back->triangle_materials == expected_materials);
    }

    // Empty uvs store (0, 0); no materials means no material table.
    res::PokoMesh bare = quad();
    bare.uvs.clear();
    bare.materials.clear();
    bare.triangle_materials.clear();
    const auto bare_bytes = res::serialize_pokomesh_v3(bare);
    CHECK(!bare_bytes.empty());
    auto bare_back = res::parse_pokomesh(bare_bytes.data(), bare_bytes.size(), &error);
    CHECK(bare_back != nullptr);
    if (bare_back) {
      CHECK(bare_back->uvs.size() == 8);
      for (float uv : bare_back->uvs) CHECK(uv == 0.f);
      CHECK(bare_back->materials.empty() && bare_back->triangle_materials.empty());
    }

    // Materials with an empty per-triangle list default every triangle to 0.
    res::PokoMesh untagged = quad();
    untagged.triangle_materials.clear();
    const auto untagged_bytes = res::serialize_pokomesh_v3(untagged);
    CHECK(!untagged_bytes.empty());
    auto untagged_back = res::parse_pokomesh(untagged_bytes.data(), untagged_bytes.size(), &error);
    const std::vector<std::uint16_t> all_zero = {0, 0};
    CHECK(untagged_back && untagged_back->triangle_materials == all_zero);

    // UVs beyond the half-float range saturate to +-65504.
    res::PokoMesh wide = bare;
    wide.uvs = {0.f, 0.f, 100000.f, -100000.f, 0.5f, -0.5f, 0.f, 0.f};
    const auto wide_bytes = res::serialize_pokomesh_v3(wide);
    CHECK(!wide_bytes.empty());
    auto wide_back = res::parse_pokomesh(wide_bytes.data(), wide_bytes.size(), &error);
    CHECK(wide_back && wide_back->uvs.size() == 8);
    if (wide_back && wide_back->uvs.size() == 8) {
      CHECK(wide_back->uvs[2] == 65504.f);
      CHECK(wide_back->uvs[3] == -65504.f);
      CHECK(wide_back->uvs[4] == 0.5f && wide_back->uvs[5] == -0.5f);
    }

    // v2 files still load and leave the v3 fields empty.
    const auto v2_bytes = res::serialize_pokomesh_v2(quad());
    CHECK(!v2_bytes.empty());
    auto v2_back = res::parse_pokomesh(v2_bytes.data(), v2_bytes.size(), &error);
    CHECK(v2_back && v2_back->uvs.empty() && v2_back->materials.empty() &&
          v2_back->triangle_materials.empty());

    // Serializer rejections.
    {
      res::PokoMesh bad = quad();
      bad.uvs.resize(7);
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.uvs[3] = std::numeric_limits<float>::quiet_NaN();
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.uvs[1] = std::numeric_limits<float>::infinity();
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.materials[0].base_color[1] = 1.5f;
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.materials[0].roughness = -0.01f;
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.materials[0].metallic = 2.f;
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.triangle_materials = {0, 2};
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.triangle_materials = {0};
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.materials.clear();
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.materials.assign(65536, res::PokoMaterial{});
      CHECK(res::serialize_pokomesh_v3(bad).empty());
      bad = quad();
      bad.indices = {0, 1};
      CHECK(res::serialize_pokomesh_v3(bad).empty());
    }

    // Reader rejections on the valid v3 blob, one field broken at a time.
    {
      const std::size_t pos_bytes = (4 * 3 * 12 + 7) / 8;
      const std::size_t uv_offset = 52 + pos_bytes + 4 * 4;
      auto trunc = stored;
      trunc.pop_back();
      CHECK(!res::parse_pokomesh(trunc.data(), trunc.size(), &error));
      CHECK(!error.empty());
      auto extended = stored;
      extended.push_back(0);
      CHECK(!res::parse_pokomesh(extended.data(), extended.size(), &error));
      auto short_header = stored;
      short_header.resize(40);
      CHECK(!res::parse_pokomesh(short_header.data(), short_header.size(), &error));
      auto bad_uv = stored;
      bad_uv[uv_offset] = 0x00;
      bad_uv[uv_offset + 1] = 0x7C;  // half +infinity
      CHECK(!res::parse_pokomesh(bad_uv.data(), bad_uv.size(), &error));
      auto bad_reserved = stored;
      bad_reserved[48] = 1;
      CHECK(!res::parse_pokomesh(bad_reserved.data(), bad_reserved.size(), &error));
      const std::size_t mcount_offset = stored.size() - (4 + 2 * 6 + 2 * 2);
      auto too_many = stored;
      const std::uint32_t huge = 65536;
      for (int i = 0; i < 4; ++i)
        too_many[mcount_offset + i] = static_cast<std::uint8_t>(huge >> (8 * i));
      CHECK(!res::parse_pokomesh(too_many.data(), too_many.size(), &error));
      CHECK(!error.empty());
      auto bad_tri = stored;
      bad_tri[stored.size() - 1] = 0;
      bad_tri[stored.size() - 2] = 5;  // second triangle -> material 5 of 2
      CHECK(!res::parse_pokomesh(bad_tri.data(), bad_tri.size(), &error));
      CHECK(!error.empty());
      auto bad_ver = stored;
      bad_ver[4] = 4;
      CHECK(!res::parse_pokomesh(bad_ver.data(), bad_ver.size(), &error));
    }
  }

  fs::remove_all(dir, ec);
  if (failures == 0) std::puts("PASS: PMES mesh loader accept/reject paths");
  return failures ? 1 : 0;
}
