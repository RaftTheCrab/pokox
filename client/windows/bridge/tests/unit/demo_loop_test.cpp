// G2-RERUN: the client demo loop is deterministic and the rule actually acts.
#include "poko/shell/demo_loop.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#ifndef POKO_ARENA_DEMO_PKX_PATH
#define POKO_ARENA_DEMO_PKX_PATH "assets/scenes/arena_demo.pkx"
#endif
#ifndef POKO_DEMO_RULE_PATH
#define POKO_DEMO_RULE_PATH "assets/rules/demo_arena_score.mute"
#endif

namespace {

int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

std::string read_file(const char* path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::cerr << "FAIL: cannot read " << path << '\n';
    ++failures;
    return {};
  }
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::uint64_t> run(poko::shell::DemoLoop& loop, std::uint32_t ticks) {
  std::vector<std::uint64_t> hashes;
  hashes.reserve(ticks);
  std::string error;
  for (std::uint32_t n = 0; n < ticks; ++n) {
    const auto hash = loop.tick(&error);
    if (!hash.has_value()) {
      std::cerr << "FAIL: tick " << n << ": " << error << '\n';
      ++failures;
      return hashes;
    }
    hashes.push_back(*hash);
  }
  return hashes;
}

void test_two_runs_agree(const std::string& scene, const std::string& rule) {
  poko::shell::DemoLoop first;
  poko::shell::DemoLoop second;
  std::string error;
  check(first.open(scene, "demo_arena_score", rule, &error), "first loop opens");
  check(second.open(scene, "demo_arena_score", rule, &error), "second loop opens");
  const auto a = run(first, 600);
  const auto b = run(second, 600);
  check(a.size() == 600 && b.size() == 600, "both runs complete");
  check(a == b, "two runs produce the same tick hashes");
  check(first.score() == second.score(), "two runs produce the same score");
}

void test_hashes_move_and_the_rule_acts(const std::string& scene, const std::string& rule) {
  poko::shell::DemoLoop loop;
  std::string error;
  check(loop.open(scene, "demo_arena_score", rule, &error), "loop opens");

  bool distinct = true;
  std::uint64_t previous = 0;
  bool saw_push_yaw = false;
  for (std::uint32_t n = 0; n < 10'000; ++n) {
    const auto hash = loop.tick(&error);
    if (!hash.has_value()) {
      std::cerr << "FAIL: tick " << n << ": " << error << '\n';
      ++failures;
      return;
    }
    if (n > 0 && *hash == previous) distinct = false;
    previous = *hash;

    for (const std::uint32_t handle : poko::mute::world_query(loop.world(), 2)) {
      const poko::mute::WorldEntity* player = poko::mute::world_find(loop.world(), handle);
      if (player != nullptr && player->yaw.raw() == 16384) saw_push_yaw = true;
    }
  }
  check(distinct, "consecutive tick hashes differ");
  check(loop.score() > 0, "the rule scores while the player crosses the goal pad");
  check(saw_push_yaw, "the rule's pillar push reaches the world");
}

void test_open_rejects_the_wrong_rule(const std::string& scene, const std::string& rule) {
  poko::shell::DemoLoop loop;
  std::string error;
  check(!loop.open(scene, "not_the_demo_rule", rule, &error), "wrong rule name is rejected");
  check(!loop.is_open(), "a rejected open leaves the loop closed");
  check(!error.empty(), "a rejected open explains itself");
}

}  // namespace

int main() {
  const std::string scene = read_file(POKO_ARENA_DEMO_PKX_PATH);
  const std::string rule = read_file(POKO_DEMO_RULE_PATH);
  if (scene.empty() || rule.empty()) return 1;

  test_two_runs_agree(scene, rule);
  test_hashes_move_and_the_rule_acts(scene, rule);
  test_open_rejects_the_wrong_rule(scene, rule);

  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "demo loop tests passed\n";
  return 0;
}
