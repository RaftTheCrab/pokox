#include "poko/studio/scene_editor.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void print_usage() {
  std::cerr
      << "Usage: pokox_studio_min --out-dir <dir> [--stem <name>] "
         "[--rule <module>] [--place <name:mesh:x:y:z> ...]\n";
}

bool parse_place_arg(std::string_view arg,
                     std::string& name,
                     std::string& mesh,
                     poko::scene::Transform& xform) {
  const std::size_t p1 = arg.find(':');
  if (p1 == std::string_view::npos) return false;
  const std::size_t p2 = arg.find(':', p1 + 1);
  if (p2 == std::string_view::npos) return false;
  const std::size_t p3 = arg.find(':', p2 + 1);
  if (p3 == std::string_view::npos) return false;
  const std::size_t p4 = arg.find(':', p3 + 1);
  if (p4 == std::string_view::npos) return false;

  name = std::string(arg.substr(0, p1));
  mesh = std::string(arg.substr(p1 + 1, p2 - p1 - 1));
  try {
    const double x = std::stod(std::string(arg.substr(p2 + 1, p3 - p2 - 1)));
    const double y = std::stod(std::string(arg.substr(p3 + 1, p4 - p3 - 1)));
    const double z = std::stod(std::string(arg.substr(p4 + 1)));
    auto to_fixed = [](double v) {
      return poko::math::Fixed::from_raw(
          static_cast<std::int32_t>(std::llround(v * poko::math::Fixed::kScale)));
    };
    xform.translation =
        poko::math::FixedVec3{to_fixed(x), to_fixed(y), to_fixed(z)};
  } catch (...) {
    return false;
  }
  return !name.empty();
}

}  // namespace

int main(int argc, char** argv) {
  std::string out_dir;
  std::string stem = "demo_scene";
  std::string rule_module = "arena_rule";

  poko::studio::SceneEditor editor;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--out-dir" && i + 1 < argc) {
      out_dir = argv[++i];
    } else if (arg == "--stem" && i + 1 < argc) {
      stem = argv[++i];
    } else if (arg == "--rule" && i + 1 < argc) {
      rule_module = argv[++i];
    } else if (arg == "--place" && i + 1 < argc) {
      std::string name;
      std::string mesh;
      poko::scene::Transform xform;
      if (!parse_place_arg(argv[++i], name, mesh, xform)) {
        std::cerr << "Invalid --place spec\n";
        return 2;
      }
      poko::studio::EditorError err;
      if (editor.place_object(std::move(name), std::move(mesh), xform,
                              std::nullopt, &err) == 0) {
        std::cerr << "place_object failed: " << err.detail << "\n";
        return 1;
      }
    } else if (arg == "--help" || arg == "-h") {
      print_usage();
      return 0;
    } else {
      print_usage();
      return 2;
    }
  }

  if (out_dir.empty()) {
    print_usage();
    return 2;
  }

  if (auto err = editor.set_rule(editor.document().root, rule_module); err) {
    std::cerr << "set_rule failed: " << err.detail << "\n";
    return 1;
  }

  if (auto err = editor.export_to_directory(out_dir, stem); err) {
    std::cerr << "export failed: " << err.detail << "\n";
    return 1;
  }

  std::cout << "Exported " << stem << ".pkx and " << stem << ".pkb to "
            << out_dir << " (" << editor.document().entities.size()
            << " entities)\n";
  return 0;
}
