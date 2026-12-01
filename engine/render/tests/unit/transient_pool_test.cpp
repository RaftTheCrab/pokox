// ENG-41: the transient pool hands back the same target for an identical
// description and releases one only after a full idle window without a
// request. "GPU" targets are plain heap objects created and destroyed by the
// hooks, so reuse and release are checked without a device.
#include "poko/render/framegraph/transient_pool.hpp"

#include <cstdio>
#include <utility>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using poko::render::RenderTargetDesc;
using poko::render::TransientRenderTargetPool;

struct Target {
  int id = 0;
};

struct FakeCreate {
  int next_id = 1;
  bool fail_next = false;
  std::vector<int> destroyed;  // ids in destroy order
  int throw_on_id = -1;
};

void* create_target(const RenderTargetDesc&, void* user) {
  auto* state = static_cast<FakeCreate*>(user);
  if (state->fail_next) {
    state->fail_next = false;
    return nullptr;
  }
  return new Target{state->next_id++};
}

void destroy_target(void* handle, void* user) {
  auto* state = static_cast<FakeCreate*>(user);
  auto* target = static_cast<Target*>(handle);
  const int id = target->id;
  state->destroyed.push_back(id);
  if (id == state->throw_on_id) throw id;
  delete target;
}

RenderTargetDesc desc(std::uint32_t width, std::uint32_t height, std::uint32_t format) {
  return RenderTargetDesc{width, height, format};
}

void test_identical_description_reuses_target() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  void* first = pool.acquire(desc(640, 360, 1));
  void* second = pool.acquire(desc(640, 360, 1));
  CHECK(first != nullptr);
  CHECK(first == second);
  CHECK(pool.live() == 1);
  CHECK(pool.created() == 1);
  CHECK(pool.reused() == 1);
  CHECK(state.next_id == 2);  // only one create hook call
}

void test_description_is_matched_exactly() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  void* base = pool.acquire(desc(640, 360, 1));
  void* wider = pool.acquire(desc(1280, 360, 1));
  void* taller = pool.acquire(desc(640, 720, 1));
  void* other_format = pool.acquire(desc(640, 360, 2));
  CHECK(base != wider);
  CHECK(base != taller);
  CHECK(base != other_format);
  CHECK(pool.live() == 4);
  CHECK(pool.created() == 4);
  CHECK(pool.reused() == 0);
}

void test_unused_target_is_released_at_sixty_frames() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  auto* target = static_cast<Target*>(pool.acquire(desc(320, 200, 1)));
  CHECK(target != nullptr);
  const int target_id = target->id;

  for (std::uint32_t frame = 1; frame < TransientRenderTargetPool::kIdleFramesBeforeRelease;
       ++frame) {
    pool.advance_frame();
  }
  CHECK(pool.frames_completed() == 59);
  CHECK(pool.live() == 1);
  CHECK(pool.released() == 0);
  CHECK(state.destroyed.empty());

  pool.advance_frame();  // the 60th completed frame since the request
  CHECK(pool.frames_completed() == 60);
  CHECK(pool.live() == 0);
  CHECK(pool.released() == 1);
  CHECK(state.destroyed.size() == 1);
  CHECK(state.destroyed[0] == target_id);
}

void test_target_requested_every_frame_is_never_released() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  const RenderTargetDesc key = desc(800, 600, 3);
  for (std::uint32_t frame = 0; frame < 200; ++frame) {
    CHECK(pool.acquire(key) != nullptr);
    pool.advance_frame();
  }
  CHECK(pool.created() == 1);
  CHECK(pool.reused() == 199);
  CHECK(pool.released() == 0);
  CHECK(pool.live() == 1);
}

void test_alternating_targets_are_reused() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  const RenderTargetDesc a = desc(512, 512, 1);
  const RenderTargetDesc b = desc(256, 256, 1);
  for (std::uint32_t frame = 0; frame < 120; ++frame) {
    CHECK(pool.acquire(a) != nullptr);
    CHECK(pool.acquire(b) != nullptr);
    pool.advance_frame();
  }
  CHECK(pool.created() == 2);
  CHECK(pool.reused() == 238);
  CHECK(pool.released() == 0);
  CHECK(pool.live() == 2);
}

void test_failed_create_is_counted_and_retried() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  state.fail_next = true;
  CHECK(pool.acquire(desc(64, 64, 1)) == nullptr);
  CHECK(pool.failures() == 1);
  CHECK(pool.live() == 0);
  CHECK(pool.created() == 0);
  CHECK(pool.acquire(desc(64, 64, 1)) != nullptr);
  CHECK(pool.created() == 1);
  CHECK(pool.failures() == 1);
}

void test_throwing_destroy_is_counted_and_release_continues() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  auto* first = static_cast<Target*>(pool.acquire(desc(1, 1, 1)));
  auto* second = static_cast<Target*>(pool.acquire(desc(2, 2, 1)));
  const int first_id = first->id;
  const int second_id = second->id;
  state.throw_on_id = first_id;
  pool.release_all();
  CHECK(pool.live() == 0);
  CHECK(pool.released() == 2);  // both dropped, one destructor threw
  CHECK(pool.failures() == 1);
  CHECK(state.destroyed.size() == 2);
  CHECK(state.destroyed[0] == first_id);
  CHECK(state.destroyed[1] == second_id);
}

void test_release_all_drops_everything_in_creation_order() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target});
  auto* a = static_cast<Target*>(pool.acquire(desc(1, 1, 1)));
  auto* b = static_cast<Target*>(pool.acquire(desc(2, 2, 1)));
  auto* c = static_cast<Target*>(pool.acquire(desc(3, 3, 1)));
  const int a_id = a->id;
  const int b_id = b->id;
  const int c_id = c->id;
  pool.release_all();
  CHECK(pool.live() == 0);
  CHECK(pool.released() == 3);
  CHECK(state.destroyed.size() == 3);
  CHECK(state.destroyed[0] == a_id);
  CHECK(state.destroyed[1] == b_id);
  CHECK(state.destroyed[2] == c_id);
}

void test_destructor_releases_live_targets() {
  FakeCreate state;
  {
    TransientRenderTargetPool pool({&state, create_target, destroy_target});
    CHECK(pool.acquire(desc(1, 1, 1)) != nullptr);
    pool.advance_frame();
    CHECK(pool.acquire(desc(2, 2, 1)) != nullptr);
    CHECK(pool.live() == 2);
  }
  CHECK(state.destroyed.size() == 2);
}

void test_released_description_is_created_again() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target}, 1);
  void* first = pool.acquire(desc(4, 4, 1));
  const int first_id = static_cast<Target*>(first)->id;
  pool.advance_frame();  // idle window of 1: released after one frame
  CHECK(pool.live() == 0);
  // `first` is destroyed by now, so comparing the raw pointer to the next one
  // is undefined: the allocator may legitimately hand back the same address.
  // The target id is the stable identity, so assert a genuinely new target.
  void* second = pool.acquire(desc(4, 4, 1));
  CHECK(second != nullptr);
  CHECK(pool.created() == 2);
  CHECK(pool.reused() == 0);
  CHECK(static_cast<Target*>(second)->id != first_id);
  CHECK(state.destroyed.size() == 1);
  CHECK(state.destroyed[0] == first_id);
}

void test_custom_idle_window() {
  FakeCreate state;
  TransientRenderTargetPool pool({&state, create_target, destroy_target}, 2);
  CHECK(pool.acquire(desc(8, 8, 1)) != nullptr);
  pool.advance_frame();
  CHECK(pool.live() == 1);
  pool.advance_frame();
  CHECK(pool.live() == 0);
  CHECK(pool.released() == 1);
}

void test_missing_hooks() {
  TransientRenderTargetPool pool({});
  CHECK(pool.acquire(desc(1, 1, 1)) == nullptr);
  CHECK(pool.failures() == 1);
  CHECK(pool.live() == 0);
}
}  // namespace

int main() {
  test_identical_description_reuses_target();
  test_description_is_matched_exactly();
  test_unused_target_is_released_at_sixty_frames();
  test_target_requested_every_frame_is_never_released();
  test_alternating_targets_are_reused();
  test_failed_create_is_counted_and_retried();
  test_throwing_destroy_is_counted_and_release_continues();
  test_release_all_drops_everything_in_creation_order();
  test_destructor_releases_live_targets();
  test_released_description_is_created_again();
  test_custom_idle_window();
  test_missing_hooks();
  if (failures != 0) {
    std::fprintf(stderr, "pokox_transient_pool_test: %d failure(s)\n", failures);
    return 1;
  }
  std::printf("PASS: transient pool reuse, idle-window release, failure accounting\n");
  return 0;
}
