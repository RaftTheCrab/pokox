// The script-visible camera surface (mute/data/stdlib/camera.mute) must stay the
// same shape as CameraHostcall. A rule that calls camera_orbit() compiles against
// these declarations and the host resolves them by id, so a rename or a moved id
// on either side is a runtime bug that no other test can see.
#include "poko/mute/declaration.hpp"
#include "poko/mute/stdlib_camera.hpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

std::string read_surface(const char* path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "FAIL cannot open %s\n", path);
    ++failures;
    return {};
  }
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

struct Expected {
  const char* name;
  std::uint32_t id;
  std::size_t arity;
};

constexpr Expected kExpected[] = {
    {"camera_count", 137, 0}, {"camera_at", 138, 1},   {"camera_view", 139, 2},
    {"camera_set_view", 140, 7}, {"camera_orbit", 141, 3}, {"camera_zoom", 142, 2},
};

}  // namespace

int main() {
  const std::string source = read_surface(MUTE_CAMERA_SURFACE);
  if (source.empty()) return 1;

  auto parsed = poko::mute::parse_declarations(source);
  const auto* decls = std::get_if<poko::mute::DeclarationAst>(&parsed);
  CHECK(decls != nullptr);
  if (decls == nullptr) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  std::vector<const poko::mute::DeclarationNode*> hosts;
  for (const auto& node : decls->nodes()) {
    if (node.kind == poko::mute::DeclarationKind::host_decl) hosts.push_back(&node);
  }
  CHECK(hosts.size() == std::size(kExpected));
  // Declarations only: the surface file carries no function bodies, because a
  // wrapper that outgrows a one-line host binding belongs in a rule, not here.
  for (const auto& node : decls->nodes()) {
    CHECK(node.body == poko::mute::no_declaration);
  }

  if (hosts.size() == std::size(kExpected)) {
    for (std::size_t i = 0; i < std::size(kExpected); ++i) {
      const auto& node = *hosts[i];
      const Expected& want = kExpected[i];
      CHECK(node.spelling == want.name);
      CHECK(node.hostcall_id == want.id);
      CHECK(node.children.size() == want.arity);
    }

    // The ids the file declares are the ids the host dispatches on.
    CHECK(hosts[0]->hostcall_id ==
          static_cast<std::uint32_t>(poko::mute::CameraHostcall::camera_count));
    CHECK(hosts[1]->hostcall_id ==
          static_cast<std::uint32_t>(poko::mute::CameraHostcall::camera_at));
    CHECK(hosts[2]->hostcall_id ==
          static_cast<std::uint32_t>(poko::mute::CameraHostcall::camera_view));
    CHECK(hosts[3]->hostcall_id == static_cast<std::uint32_t>(
                                       poko::mute::CameraHostcall::camera_set_view));
    CHECK(hosts[4]->hostcall_id ==
          static_cast<std::uint32_t>(poko::mute::CameraHostcall::camera_orbit));
    CHECK(hosts[5]->hostcall_id ==
          static_cast<std::uint32_t>(poko::mute::CameraHostcall::camera_zoom));
  }

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("STDLIB_CAMERA_SURFACE_OK\n");
  return 0;
}
