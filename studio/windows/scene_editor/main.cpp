#include "poko/studio/scene_editor.hpp"
#include "poko/studio/project_publisher.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

void print_usage() {
  std::cerr
      << "Usage: pokox_studio_min --out-dir <dir> [--stem <name>] "
         "[--rule <module>] [--place <name:mesh:x:y:z> ...]\n"
         "       pokox_studio_min --publish --word <word> [--control-host <h>] "
         "[--control-port <p>] [--game-id <id>] [--developer-id <id>] [--asset-dir <dir>] "
         "[--out-dir <dir>] [--stem <name>] [--rule <module>] [--place <name:mesh:x:y:z> ...]\n";
}

// Collects the mesh asset keys the authored scene references, in stable
// order — these are the keys the asset manifest must cover.
std::set<std::string> collect_mesh_keys(const poko::studio::SceneEditor& editor) {
  std::set<std::string> keys;
  for (const auto& entity : editor.document().entities) {
    if (entity.mesh) keys.insert(*entity.mesh);
  }
  return keys;
}

bool read_bytes(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const auto size = in.tellg();
  if (size < 0) return false;
  out.resize(static_cast<std::size_t>(size));
  in.seekg(0, std::ios::beg);
  if (size > 0) {
    in.read(reinterpret_cast<char*>(out.data()), size);
  }
  return in.good() || in.eof();
}

// PUB-03 lint, lint-only per ADR 0001: the authored scene's export must be
// byte-deterministic (export twice, compare), and the scene is inert data —
// a `.pkx` carries no executable content, so the capability ceiling is
// satisfied by construction; creator Mute does not execute in P5.
bool determinism_lint(const poko::studio::SceneEditor& editor, std::uint64_t seed,
                      std::string& error) {
  const auto first = editor.export_scene(seed);
  const auto second = editor.export_scene(seed);
  if (first.error || second.error) {
    error = first.error ? first.error.detail : second.error.detail;
    return false;
  }
  if (first.pkx_bytes != second.pkx_bytes ||
      first.pkb_schema_text != second.pkb_schema_text) {
    error = "determinism lint failed: two exports of the same scene differ";
    return false;
  }
  return true;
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

  // D3 publish-mode state. The service token comes from the operator's
  // config (POKO_TICKET_SECRET); there is deliberately no flag for it.
  bool publish = false;
  std::string control_host = "127.0.0.1";
  int control_port = 8787;
  std::string game_id = "studio-local";
  std::string developer_id = "operator";
  std::string word;
  std::string asset_dir;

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
    } else if (arg == "--publish") {
      publish = true;
    } else if (arg == "--control-host" && i + 1 < argc) {
      control_host = argv[++i];
    } else if (arg == "--control-port" && i + 1 < argc) {
      control_port = std::atoi(argv[++i]);
    } else if (arg == "--game-id" && i + 1 < argc) {
      game_id = argv[++i];
    } else if (arg == "--developer-id" && i + 1 < argc) {
      developer_id = argv[++i];
    } else if (arg == "--word" && i + 1 < argc) {
      word = argv[++i];
    } else if (arg == "--asset-dir" && i + 1 < argc) {
      asset_dir = argv[++i];
    } else if (arg == "--help" || arg == "-h") {
      print_usage();
      return 0;
    } else {
      print_usage();
      return 2;
    }
  }

  if (auto err = editor.set_rule(editor.document().root, rule_module); err) {
    std::cerr << "set_rule failed: " << err.detail << "\n";
    return 1;
  }

  if (publish) {
    if (word.empty()) {
      std::cerr << "--publish requires --word\n";
      return 2;
    }
    const char* secret = std::getenv("POKO_TICKET_SECRET");
    if (secret == nullptr || *secret == '\0') {
      std::cerr << "--publish requires the operator ticket secret in POKO_TICKET_SECRET\n";
      return 2;
    }

    // PUB-03 lint, lint-only: determinism first, so every refusal lands
    // before any byte leaves the machine.
    std::string lint_error;
    if (!determinism_lint(editor, /*seed=*/1, lint_error)) {
      std::cerr << "lint failed: " << lint_error << "\n";
      return 1;
    }

    // Every referenced mesh key must resolve to a PMES file under
    // --asset-dir; those bytes ship with the publish as the asset manifest.
    poko::studio::PublishOptions options;
    options.ticket_secret = secret;
    for (const auto& key : collect_mesh_keys(editor)) {
      if (asset_dir.empty()) {
        std::cerr << "scene references mesh key '" << key
                  << "' but no --asset-dir was given\n";
        return 2;
      }
      poko::studio::PublishAsset asset;
      asset.key = key;
      if (!read_bytes(std::filesystem::path(asset_dir) / (key + ".pmes"),
                      asset.pmes_bytes) ||
          asset.pmes_bytes.empty()) {
        std::cerr << "mesh key '" << key << "' has no readable " << key
                  << ".pmes under " << asset_dir << "\n";
        return 1;
      }
      options.assets.push_back(std::move(asset));
    }

    // The publish ships a UI document too; a minimal HUD keeps the CLI
    // self-contained.
    poko::studio::UiMakerSession ui;
    std::string ui_err;
    constexpr const char* kHud = R"({
      "id": "hudRoot",
      "type": "Panel",
      "layout": { "anchor": "Stretch", "width": "fill", "height": "fill" }
    })";
    if (!ui.apply_ui_json(kHud, {}, {0, 0, 1280, 720}, &ui_err)) {
      std::cerr << "UI authoring failed: " << ui_err << "\n";
      return 1;
    }
    const auto bundle = poko::studio::ProjectPublisher::build_bundle(editor, ui);
    if (!bundle.ok) {
      std::cerr << "bundle failed: " << bundle.error << "\n";
      return 1;
    }

    const auto receipt = poko::studio::ProjectPublisher::publish_bundle(
        control_host, static_cast<std::uint16_t>(control_port), game_id,
        developer_id, word, bundle, options);
    if (!receipt.ok) {
      std::cerr << "publish failed: " << receipt.error << "\n";
      return 1;
    }
    std::cout << "Published word '" << receipt.word << "' position "
              << receipt.position << " word_key " << receipt.word_key << "\n";
    if (!out_dir.empty()) {
      if (auto err = editor.export_to_directory(out_dir, stem); err) {
        std::cerr << "export failed: " << err.detail << "\n";
        return 1;
      }
    }
    return 0;
  }

  if (out_dir.empty()) {
    print_usage();
    return 2;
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
