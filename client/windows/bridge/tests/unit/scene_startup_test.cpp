#include "poko/shell/scene_startup.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>

#ifndef POKO_ARENA_DEMO_PKX_PATH
#define POKO_ARENA_DEMO_PKX_PATH "assets/scenes/arena_demo.pkx"
#endif

namespace {

using poko::shell::SceneStartupSession;

void test_startup_loads_arena_demo_and_defers_ticks() {
  SceneStartupSession session;
  PokoSceneStatus status{};
  assert(session.start_from_file(POKO_ARENA_DEMO_PKX_PATH, &status));
  assert(status.code == POKO_SCENE_OK);

  // arena_demo.pkx exported by STU-min has 4 entities:
  // id 1 (root), id 2 (arena_floor), id 3 (pillar_north), id 4 (goal_pad).
  assert(session.entity_count() == 4);
  assert(session.live_assets() == 3);

  PokoSceneEntity e0{};
  assert(session.read_entity(0, &e0));
  assert(e0.id == 1);
  assert(e0.mesh_slot == 0);

  PokoSceneEntity e1{};
  assert(session.read_entity(1, &e1));
  assert(e1.id == 2);
  assert(e1.mesh_slot != 0);

  // Queue deferred structural changes (not visible until tick_flush).
  const char* tags[] = {"pickup"};
  assert(session.queue_spawn(100, "coin_1", tags, 1));
  assert(session.queue_despawn(4));
  assert(session.pending_commands() == 2);
  assert(session.entity_count() == 4);
  assert(session.index_of(100) == SIZE_MAX);

  // Flush at tick boundary.
  std::size_t applied = 0;
  std::size_t rejected = 0;
  assert(session.tick_flush(&applied, &rejected, &status));
  assert(status.code == POKO_SCENE_OK);
  assert(applied == 2);
  assert(rejected == 0);
  assert(session.pending_commands() == 0);
  assert(session.entity_count() == 4);  // 4 + 1 spawn - 1 despawn
  assert(session.index_of(100) != SIZE_MAX);
  assert(session.index_of(4) == SIZE_MAX);

  session.reset();
  assert(session.entity_count() == 0);
  assert(session.live_assets() == 0);
}

void test_missing_file_reports_io_error() {
  SceneStartupSession session;
  PokoSceneStatus status{};
  assert(!session.start_from_file("assets/scenes/does_not_exist.pkx", &status));
  assert(status.code == POKO_SCENE_ERR_IO ||
         status.code == POKO_SCENE_ERR_FORMAT);
}

}  // namespace

int main() {
  test_startup_loads_arena_demo_and_defers_ticks();
  test_missing_file_reports_io_error();
  std::cout << "scene_startup_test: all checks passed\n";
  return 0;
}
