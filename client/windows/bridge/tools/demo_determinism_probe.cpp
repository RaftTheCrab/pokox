// G2-RERUN: the client demo loop, run headless for a fixed number of ticks.
//
// Prints one line per tick ("tick <n> <hex hash>") after first driving the real
// client startup path (INT-01, `SceneStartupSession`) over the same scene file,
// so a determinism re-run covers the client's startup, the scene's Mute rule and
// the pose projection together. Two runs are compared byte-for-byte by
// `test_demo_determinism.py`; nothing here reads the clock, the network or the
// environment.
#include "poko/shell/demo_loop.hpp"
#include "poko/shell/scene_startup.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

std::string read_file(const char* path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::uint32_t parse_ticks(std::string_view text) {
  std::uint32_t value = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return 0;
  return value;
}

}  // namespace

int main(int argc, char** argv) {
  const char* scene_path = "assets/scenes/arena_demo.pkx";
  const char* rule_path = "assets/rules/demo_arena_score.mute";
  std::string_view rule_name = "demo_arena_score";
  std::uint32_t ticks = 10'000;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--scene" && i + 1 < argc) {
      scene_path = argv[++i];
    } else if (arg == "--rule" && i + 1 < argc) {
      rule_path = argv[++i];
    } else if (arg == "--rule-name" && i + 1 < argc) {
      rule_name = argv[++i];
    } else if (arg == "--ticks" && i + 1 < argc) {
      ticks = parse_ticks(argv[++i]);
    } else {
      std::cerr << "usage: " << argv[0]
                << " [--scene PATH] [--rule PATH] [--rule-name NAME] [--ticks N]\n";
      return 2;
    }
  }
  if (ticks == 0) {
    std::cerr << "ticks must be a positive count\n";
    return 2;
  }

  const std::string scene_bytes = read_file(scene_path);
  if (scene_bytes.empty()) {
    std::cerr << "cannot read scene: " << scene_path << '\n';
    return 1;
  }
  const std::string rule_source = read_file(rule_path);
  if (rule_source.empty()) {
    std::cerr << "cannot read rule: " << rule_path << '\n';
    return 1;
  }

  poko::shell::SceneStartupSession startup;
  PokoSceneStatus status{};
  if (!startup.start_from_file(scene_path, &status)) {
    std::cerr << "client startup rejected the scene: code " << status.code << '\n';
    return 1;
  }

  poko::shell::DemoLoop loop;
  std::string error;
  if (!loop.open(scene_bytes, rule_name, rule_source, &error)) {
    std::cerr << "demo loop failed to open: " << error << '\n';
    return 1;
  }

  std::vector<char> line;
  line.reserve(64);
  std::cout << "scene entities " << startup.entity_count() << '\n';
  std::cout << "rule " << rule_name << " ticks " << ticks << '\n';
  for (std::uint32_t n = 0; n < ticks; ++n) {
    const auto hash = loop.tick(&error);
    if (!hash.has_value()) {
      std::cerr << "tick " << n << " failed: " << error << '\n';
      return 1;
    }
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx",
                  static_cast<unsigned long long>(*hash));
    std::cout << "tick " << n << ' ' << hex << '\n';
  }
  std::cout << "final score " << loop.score() << '\n';
  return 0;
}
