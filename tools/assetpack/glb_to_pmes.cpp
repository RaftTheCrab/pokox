// AST-04: GLB -> runtime PMES v2 mesh. The engine loads .pmes at runtime
// (pokox_cube --mesh, scene mesh assets), so this is the step that turns a
// Blender character export into something a frame can draw.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "poko/resource/gltf_import.hpp"
#include "poko/resource/pokomesh.hpp"

int main(int argc, char** argv) {
  if (argc < 3 || argc > 4) {
    std::fprintf(stderr, "Usage: %s input.glb output.pmes [scene-index]\n", argv[0]);
    return 2;
  }
  std::uint32_t scene_index = 0;
  if (argc == 4) {
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(argv[3], &end, 10);
    if (!end || *end != '\0') {
      std::fprintf(stderr, "scene-index must be a non-negative integer\n");
      return 2;
    }
    scene_index = static_cast<std::uint32_t>(parsed);
  }

  std::string error;
  poko::resource::GltfImportStats stats;
  auto mesh = poko::resource::load_glb_scene(argv[1], &error, &stats, scene_index);
  if (!mesh) {
    std::fprintf(stderr, "%s: %s\n", argv[1], error.empty() ? "import failed" : error.c_str());
    return 1;
  }
  const auto bytes = poko::resource::serialize_pokomesh_v2(*mesh);
  if (bytes.empty()) {
    std::fprintf(stderr, "%s: PMES v2 encoding failed\n", argv[1]);
    return 1;
  }
  std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
  if (!out) {
    std::fprintf(stderr, "%s: cannot open for writing\n", argv[2]);
    return 1;
  }
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!out) {
    std::fprintf(stderr, "%s: short write\n", argv[2]);
    return 1;
  }

  std::printf("%s -> %s: %zu vertices, %zu triangles, %zu bytes (scene %u, %u mesh(es))\n",
              argv[1], argv[2], mesh->vertices.size(), mesh->indices.size() / 3u, bytes.size(),
              scene_index, stats.mesh_count);
  return 0;
}
