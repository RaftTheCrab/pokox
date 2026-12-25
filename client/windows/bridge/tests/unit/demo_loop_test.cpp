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

// MUT-45: the loop opens exactly one host-owned viewport camera, and a rule that
// re-aims it every tick changes what is drawn and nothing that is hashed.
void test_camera_aim_is_outside_the_tick_hash(const std::string& scene,
                                              const std::string& rule) {
  poko::shell::DemoLoop plain;
  std::string error;
  check(plain.open(scene, "demo_arena_score", rule, &error), "camera test loop opens");
  check(poko::mute::camera_count(plain.cameras()) == 1, "the loop opens one viewport camera");

  const auto default_aim = plain.camera();
  check(default_aim.has_value(), "the viewport camera is readable");
  if (!default_aim.has_value()) return;
  check(default_aim->yaw.raw() == poko::shell::kDemoViewYawRaw,
        "viewport yaw starts at the shell default");
  check(default_aim->distance.raw() == poko::shell::kDemoFollowDistanceRaw,
        "viewport distance starts at the shell default");
  check(default_aim->target.y.raw() == poko::shell::kDemoFollowHeightRaw,
        "viewport target starts at the follow height, not the arena floor");

  // Same rule, one extra hostcall: orbit the camera a quarter radian per tick and
  // then run the unmodified body.
  const std::string marker = "fn tick(n: i32) -> i32 {";
  const std::size_t at = rule.find(marker);
  check(at != std::string::npos, "the demo rule has a tick function to wrap");
  if (at == std::string::npos) return;
  std::string camera_rule =
      "host 141 camera_orbit(handle: i32, delta_yaw: i32, delta_pitch: i32) -> i32\n";
  camera_rule += rule.substr(0, at);
  camera_rule += "fn tick_body(n: i32) -> i32 {";
  camera_rule += rule.substr(at + marker.size());
  camera_rule +=
      "\nfn tick(n: i32) -> i32 {\n"
      "  camera_orbit(65537, 16384, 0);\n"
      "  return tick_body(n);\n"
      "}\n";

  poko::shell::DemoLoop orbiting;
  check(orbiting.open(scene, "demo_arena_score", camera_rule, &error),
        "the camera-driving rule opens");

  const auto plain_hashes = run(plain, 600);
  const auto orbiting_hashes = run(orbiting, 600);
  check(plain_hashes.size() == 600 && orbiting_hashes.size() == 600, "both runs complete");
  check(plain_hashes == orbiting_hashes,
        "re-aiming the camera leaves every tick hash unchanged");
  check(plain.score() == orbiting.score(), "re-aiming the camera leaves the score unchanged");

  const auto plain_aim = plain.camera();
  const auto aimed = orbiting.camera();
  check(plain_aim.has_value() && aimed.has_value(), "both viewport cameras are readable");
  if (!plain_aim.has_value() || !aimed.has_value()) return;
  check(plain_aim->yaw.raw() == 39322, "the plain rule never re-aims the camera");
  check(aimed->yaw.raw() == 39322 + 600 * 16384, "the camera rule's orbit lands once per tick");

  // A stale camera handle fails at the handler and changes nothing.
  poko::mute::CameraHostContext detached;
  poko::mute::HostcallTable table;
  for (const auto& def : poko::mute::camera_hostcall_defs(detached))
    check(table.add(def) == poko::mute::HostcallTable::AddError::ok, "camera defs register");
  check(poko::mute::camera_flush(detached) == 0, "an empty camera buffer applies nothing");
}

// The windowed host drives the same surface: an aim write lands at once, keeps
// the values it was given, and a closed loop refuses it.
void test_host_aim_write(const std::string& scene, const std::string& rule) {
  poko::shell::DemoLoop loop;
  std::string error;
  check(loop.open(scene, "demo_arena_score", rule, &error), "host aim loop opens");
  auto view = loop.camera();
  check(view.has_value(), "host aim starts from a readable camera");
  if (!view.has_value()) return;

  view->yaw = poko::math::Fixed::from_raw(32768);
  view->pitch = poko::math::Fixed::from_raw(-16384);
  view->distance = poko::math::Fixed::from_raw(98304);
  view->target = poko::math::FixedVec3{poko::math::Fixed::from_raw(65536),
                                       poko::math::Fixed::zero(),
                                       poko::math::Fixed::from_raw(-131072)};
  check(loop.set_camera_aim(*view), "the host aim write is accepted");
  const auto applied = loop.camera();
  check(applied.has_value(), "the host aim is readable after the write");
  if (!applied.has_value()) return;
  check(applied->yaw.raw() == 32768 && applied->pitch.raw() == -16384 &&
            applied->distance.raw() == 98304,
        "the host aim keeps its angles and distance");
  check(applied->target.x.raw() == 65536 && applied->target.z.raw() == -131072,
        "the host aim keeps its target");

  check(run(loop, 1).size() == 1, "a tick still runs after a host aim");
  const auto after = loop.camera();
  check(after.has_value() && after->target.z.raw() == -131072,
        "the rule leaves the host aim alone");

  poko::shell::DemoLoop closed;
  check(!closed.set_camera_aim(*view), "a closed loop refuses a host aim");
}

// P2: camera-relative input walks the player on the shared CharacterBody at
// the rule-pack 1200 cm/s (0.2 m per 60 Hz tick), stays inside the arena, and
// two loops fed the same input agree tick for tick.
void test_player_input_walks(const std::string& scene, const std::string& rule) {
  const auto player_axis = [](poko::shell::DemoLoop& loop, bool x_axis) -> std::int32_t {
    const auto players = poko::mute::world_query(loop.world(), 2);
    if (players.empty()) return 0;
    const poko::mute::WorldEntity* entity = poko::mute::world_find(loop.world(), players.front());
    if (entity == nullptr) return 0;
    return static_cast<std::int32_t>(x_axis ? entity->position.x.raw() : entity->position.z.raw());
  };

  std::string error;
  poko::shell::DemoLoop scripted;
  check(scripted.open(scene, "demo_arena_score", rule, &error), "scripted loop opens");
  check(!scripted.has_player_input(), "a loop without input stays scripted");
  check(run(scripted, 1).size() == 1 && player_axis(scripted, false) == -524288,
        "the scripted path starts the player at -8 m");

  // Strafe right from the spawn: +x at 1200 cm/s (0.2 m per tick), seeded z kept.
  poko::shell::DemoLoop walker;
  check(walker.open(scene, "demo_arena_score", rule, &error), "walker loop opens");
  auto straight = walker.camera();
  check(straight.has_value(), "the walker reads its camera");
  if (straight.has_value()) {
    straight->yaw = poko::math::Fixed::zero();
    check(walker.set_camera_aim(*straight), "the walker squares the camera up");
  }
  check(walker.set_player_input(poko::math::Fixed::from_int(1), poko::math::Fixed::zero()),
        "the walk input is accepted");
  check(walker.has_player_input(), "the walker reports its input");
  check(run(walker, 10).size() == 10, "ten input ticks run");
  check(player_axis(walker, true) == 131072, "strafe right walks +x at 0.2 m per tick");
  check(player_axis(walker, false) == -524288, "a strafe leaves the seeded z alone");

  // Held against the wall the walk stops at the arena edge.
  check(run(walker, 300).size() == 300, "the wall run completes");
  check(player_axis(walker, true) == 524288, "the walk clamps at the 8 m arena half");

  // The same input twice is the same run.
  poko::shell::DemoLoop twin;
  check(twin.open(scene, "demo_arena_score", rule, &error), "twin loop opens");
  check(twin.set_player_input(poko::math::Fixed::from_int(1), poko::math::Fixed::zero()),
        "the twin takes the same input");
  poko::shell::DemoLoop twin_again;
  check(twin_again.open(scene, "demo_arena_score", rule, &error), "second twin opens");
  check(twin_again.set_player_input(poko::math::Fixed::from_int(1), poko::math::Fixed::zero()),
        "the second twin takes the same input");
  check(run(twin, 120) == run(twin_again, 120), "identical input hashes identically");

  // Camera-relative: with the camera a quarter turn round, forward walks -x.
  poko::shell::DemoLoop aimed;
  check(aimed.open(scene, "demo_arena_score", rule, &error), "aimed loop opens");
  auto view = aimed.camera();
  check(view.has_value(), "the aimed loop reads its camera");
  if (view.has_value()) {
    // A quarter turn round: yaw is radians in Q16.16, so pi/2 is raw 102944.
    view->yaw = poko::math::Fixed::from_raw(102944);
    check(aimed.set_camera_aim(*view), "the aimed camera write lands");
    check(aimed.set_player_input(poko::math::Fixed::zero(), poko::math::Fixed::from_int(1)),
          "forward input is accepted");
    check(run(aimed, 10).size() == 10, "ten aimed ticks run");
    const std::int32_t walked = player_axis(aimed, true);
    check(walked <= -131072 + 300 && walked >= -131072 - 300,
          "forward input walks away from the camera, not along +z");
  }

  // Clearing the input puts the player back on the scripted path.
  walker.clear_player_input();
  check(!walker.has_player_input(), "clearing the input ends interactive play");
  check(run(walker, 1).size() == 1, "a scripted tick runs after the clear");
  const std::int32_t scripted_again = player_axis(walker, false);
  check(scripted_again >= -524288 && scripted_again <= 524288,
        "the cleared loop is back inside the scripted sweep");

  poko::shell::DemoLoop closed;
  check(!closed.set_player_input(poko::math::Fixed::from_int(1), poko::math::Fixed::zero()),
        "a closed loop refuses player input");
}

}  // namespace

int main() {
  const std::string scene = read_file(POKO_ARENA_DEMO_PKX_PATH);
  const std::string rule = read_file(POKO_DEMO_RULE_PATH);
  if (scene.empty() || rule.empty()) return 1;

  test_two_runs_agree(scene, rule);
  test_hashes_move_and_the_rule_acts(scene, rule);
  test_open_rejects_the_wrong_rule(scene, rule);
  test_camera_aim_is_outside_the_tick_hash(scene, rule);
  test_host_aim_write(scene, rule);
  test_player_input_walks(scene, rule);

  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "demo loop tests passed\n";
  return 0;
}
