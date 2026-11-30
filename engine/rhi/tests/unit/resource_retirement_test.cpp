// ENG-40: the retirement list frees a dropped GPU resource only after the
// frames-in-flight ring has passed it, and the release path never waits on
// the device. The "GPU" here is a destructor hook that records the frame the
// resource was freed on, so every rule is checked without a device.
#include "poko/rhi/device/resource_retirement.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using poko::rhi::ResourceRetirement;

struct FakeGpuResource {
  std::string name;
  bool alive = true;
};

struct Freed {
  std::string name;
  std::uint32_t frame = 0;
};

std::vector<Freed> freed;
const ResourceRetirement* current_list = nullptr;

void free_resource(void* owner) noexcept {
  auto* resource = static_cast<FakeGpuResource*>(owner);
  resource->alive = false;
  freed.push_back(Freed{resource->name, current_list ? current_list->completed_frames() : 0});
}

void throwing_free(void*) noexcept(false) { throw 42; }

void reset() {
  freed.clear();
  current_list = nullptr;
}

void test_three_frame_retirement() {
  reset();
  ResourceRetirement list;  // 3 frames in flight
  current_list = &list;
  for (int i = 0; i < 5; ++i) list.complete_frame();
  FakeGpuResource a{"A"};
  list.retire(&a, free_resource);
  list.collect();
  CHECK(list.destroyed() == 0);
  CHECK(a.alive);
  CHECK(list.pending() == 1);

  list.complete_frame();
  list.complete_frame();
  list.collect();
  CHECK(list.destroyed() == 0);  // completed 7, drop at 5, ring reaches 8
  CHECK(a.alive);

  list.complete_frame();
  list.collect();
  CHECK(list.destroyed() == 1);
  CHECK(!a.alive);
  CHECK(list.pending() == 0);
  CHECK(freed.size() == 1 && freed[0].name == "A" && freed[0].frame == 8);
}

void test_release_never_waits() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"}, b{"B"}, c{"C"};
  list.retire(&a, free_resource);
  list.retire(&b, free_resource);
  list.retire(&c, free_resource);
  CHECK(freed.empty());          // no destroy on the release path
  CHECK(list.destroyed() == 0);
  CHECK(list.pending() == 3);
  CHECK(a.alive && b.alive && c.alive);
}

void test_collect_is_idempotent() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"};
  list.retire(&a, free_resource);
  for (int i = 0; i < 3; ++i) list.complete_frame();
  list.collect();
  list.collect();
  list.collect();
  CHECK(list.destroyed() == 1);
  CHECK(freed.size() == 1);  // never freed twice
}

void test_flush_on_shutdown() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"}, b{"B"};
  list.retire(&a, free_resource);
  list.complete_frame();
  list.retire(&b, free_resource);
  list.flush();
  CHECK(list.pending() == 0);
  CHECK(list.destroyed() == 2);
  CHECK(freed.size() == 2 && freed[0].name == "A" && freed[1].name == "B");
  list.flush();  // second shutdown is a no-op
  CHECK(list.destroyed() == 2);
  CHECK(freed.size() == 2);
}

void test_older_frames_released_first() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"}, b{"B"}, c{"C"};
  list.retire(&a, free_resource);
  list.complete_frame();
  list.retire(&b, free_resource);
  list.complete_frame();
  list.retire(&c, free_resource);
  for (int i = 0; i < 3; ++i) list.complete_frame();
  list.collect();
  CHECK(list.destroyed() == 3);
  CHECK(freed.size() == 3 && freed[0].name == "A" && freed[1].name == "B" &&
        freed[2].name == "C");
}

void test_throwing_destroy_does_not_strand_the_list() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"}, b{"B"}, c{"C"};
  list.retire(&a, free_resource);
  list.retire(&b, throwing_free);
  list.retire(&c, free_resource);
  for (int i = 0; i < 3; ++i) list.complete_frame();
  list.collect();
  CHECK(list.pending() == 0);  // the throw did not leave B pending forever
  CHECK(list.destroyed() == 2);
  CHECK(list.failures() == 1);
  CHECK(freed.size() == 2 && freed[0].name == "A" && freed[1].name == "C");
}

void test_zero_frames_in_flight_frees_at_once() {
  reset();
  ResourceRetirement list(0);
  current_list = &list;
  FakeGpuResource a{"A"};
  list.retire(&a, free_resource);
  list.collect();
  CHECK(list.destroyed() == 1);
  CHECK(freed.size() == 1 && freed[0].frame == 0);
}

void test_bulk_retirements_keep_fifo_order() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  std::vector<FakeGpuResource> resources(1000);
  for (std::size_t i = 0; i < resources.size(); ++i) {
    resources[i].name = "r" + std::to_string(i);
    list.retire(&resources[i], free_resource);
  }
  CHECK(list.pending() == 1000);
  for (int i = 0; i < 3; ++i) list.complete_frame();
  list.collect();
  CHECK(list.destroyed() == 1000);
  CHECK(list.pending() == 0);
  CHECK(freed.size() == 1000);
  CHECK(freed.front().name == "r0" && freed.back().name == "r999");
  bool ordered = true;
  for (std::size_t i = 0; i < freed.size(); ++i) {
    if (freed[i].name != "r" + std::to_string(i)) ordered = false;
  }
  CHECK(ordered);
}

void test_null_hook_is_ignored() {
  reset();
  ResourceRetirement list;
  current_list = &list;
  FakeGpuResource a{"A"};
  list.retire(nullptr, free_resource);
  list.retire(&a, nullptr);
  CHECK(list.pending() == 0);
  list.flush();
  CHECK(list.destroyed() == 0);
}

void test_counters() {
  reset();
  ResourceRetirement list;
  CHECK(list.frames_in_flight() == ResourceRetirement::kFramesInFlight);
  CHECK(list.completed_frames() == 0);
  list.complete_frame();
  list.complete_frame();
  CHECK(list.completed_frames() == 2);
}

}  // namespace

int main() {
  test_three_frame_retirement();
  test_release_never_waits();
  test_collect_is_idempotent();
  test_flush_on_shutdown();
  test_older_frames_released_first();
  test_throwing_destroy_does_not_strand_the_list();
  test_zero_frames_in_flight_frees_at_once();
  test_bulk_retirements_keep_fifo_order();
  test_null_hook_is_ignored();
  test_counters();
  if (failures == 0) {
    std::fprintf(stderr, "pokox_rhi_retirement_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "pokox_rhi_retirement_test: %d failure(s)\n", failures);
  return 1;
}
