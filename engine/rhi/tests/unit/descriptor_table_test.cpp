// ENG-42: one material description served by the bindless path (stable
// integer slots, one large mirrored set) and the per-draw fallback (the
// resource pointers a draw binds itself). The "GPU" is a flat array of fake
// textures and buffers, so slot reuse, generation staleness, the upload
// window and the two path representations are checked without a device.
#include "poko/rhi/device/descriptor_table.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using poko::rhi::AssignedDescriptor;
using poko::rhi::DescriptorError;
using poko::rhi::DescriptorKind;
using poko::rhi::DescriptorSlot;
using poko::rhi::DescriptorTable;
using poko::rhi::MaterialBinding;
using poko::rhi::MaterialLayout;

struct FakeTexture {
  std::uint32_t id = 0;
};

struct FakeBuffer {
  std::uint32_t id = 0;
};

FakeTexture texture_a{1};
FakeTexture texture_b{2};
FakeTexture texture_c{3};
FakeBuffer camera_buffer{10};
FakeBuffer light_buffer{11};

void test_add_resolve_and_independent_kinds() {
  DescriptorTable table(DescriptorTable::Capacity{4, 3});
  CHECK(table.capacity(DescriptorKind::texture) == 4);
  CHECK(table.capacity(DescriptorKind::buffer) == 3);
  CHECK(table.in_use(DescriptorKind::texture) == 0);

  DescriptorSlot first;
  CHECK(table.add(DescriptorKind::texture, &texture_a, first) == DescriptorError::none);
  CHECK(first.valid());
  CHECK(first.index == 0);
  CHECK(table.resolve(first) == &texture_a);

  DescriptorSlot buffer_slot;
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, buffer_slot) ==
        DescriptorError::none);
  // Separate index spaces: the first buffer is also index 0.
  CHECK(buffer_slot.kind == DescriptorKind::buffer);
  CHECK(buffer_slot.index == 0);
  CHECK(table.resolve(buffer_slot) == &camera_buffer);

  CHECK(table.in_use(DescriptorKind::texture) == 1);
  CHECK(table.in_use(DescriptorKind::buffer) == 1);
  CHECK(table.span(DescriptorKind::texture) == 1);
  CHECK(table.span(DescriptorKind::buffer) == 1);
}

void test_capacity_is_a_hard_stop() {
  DescriptorTable table(DescriptorTable::Capacity{2, 0});
  DescriptorSlot a;
  DescriptorSlot b;
  CHECK(table.add(DescriptorKind::texture, &texture_a, a) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::texture, &texture_b, b) == DescriptorError::none);

  DescriptorSlot rejected{DescriptorKind::texture, 7, 7};
  CHECK(table.add(DescriptorKind::texture, &texture_c, rejected) ==
        DescriptorError::capacity_exhausted);
  CHECK(rejected.index == 7);  // failure changed nothing, including the output
  CHECK(table.in_use(DescriptorKind::texture) == 2);
  CHECK(table.span(DescriptorKind::texture) == 2);

  DescriptorSlot no_buffers;
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, no_buffers) ==
        DescriptorError::capacity_exhausted);
}

void test_null_resource_is_refused() {
  DescriptorTable table(DescriptorTable::Capacity{1, 1});
  DescriptorSlot slot;
  CHECK(table.add(DescriptorKind::texture, nullptr, slot) ==
        DescriptorError::null_resource);
  CHECK(!slot.valid());
  CHECK(table.in_use(DescriptorKind::texture) == 0);
}

void test_release_invalidates_old_handles() {
  DescriptorTable table(DescriptorTable::Capacity{2, 1});
  DescriptorSlot slot;
  CHECK(table.add(DescriptorKind::texture, &texture_a, slot) == DescriptorError::none);
  const DescriptorSlot stale = slot;

  CHECK(table.release(slot) == DescriptorError::none);
  CHECK(table.resolve(stale) == nullptr);
  CHECK(table.in_use(DescriptorKind::texture) == 0);
  // The mirror keeps its size across a release: a shader's slot never moves.
  CHECK(table.span(DescriptorKind::texture) == 1);

  // Already released: releasing again is an invalid slot, not a double free.
  CHECK(table.release(stale) == DescriptorError::invalid_slot);
  CHECK(table.replace(stale, &texture_b) == DescriptorError::invalid_slot);

  // The freed index is reused under a new generation, so the old handle
  // stops resolving instead of aliasing the new resource.
  DescriptorSlot reused;
  CHECK(table.add(DescriptorKind::texture, &texture_b, reused) == DescriptorError::none);
  CHECK(reused.index == stale.index);
  CHECK(reused.generation > stale.generation);
  CHECK(table.resolve(reused) == &texture_b);
  CHECK(table.resolve(stale) == nullptr);
  CHECK(table.in_use(DescriptorKind::texture) == 1);
}

void test_replace_keeps_the_index() {
  DescriptorTable table(DescriptorTable::Capacity{1, 1});
  DescriptorSlot slot;
  CHECK(table.add(DescriptorKind::texture, &texture_a, slot) == DescriptorError::none);
  CHECK(table.replace(slot, &texture_c) == DescriptorError::none);
  CHECK(table.resolve(slot) == &texture_c);
  CHECK(slot.index == 0);  // materials holding the integer keep working
  CHECK(table.replace(slot, nullptr) == DescriptorError::null_resource);
  CHECK(table.resolve(slot) == &texture_c);  // failure changed nothing
}

void test_dirty_window_covers_exactly_the_changes() {
  DescriptorTable table(DescriptorTable::Capacity{4, 1});
  CHECK(!table.dirty(DescriptorKind::texture).any());

  DescriptorSlot a;
  DescriptorSlot b;
  DescriptorSlot c;
  CHECK(table.add(DescriptorKind::texture, &texture_a, a) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::texture, &texture_b, b) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::texture, &texture_c, c) == DescriptorError::none);
  auto range = table.dirty(DescriptorKind::texture);
  CHECK(range.any());
  CHECK(range.first == 0);
  CHECK(range.last == 3);

  table.clear_dirty(DescriptorKind::texture);
  CHECK(!table.dirty(DescriptorKind::texture).any());

  // Replacing only the middle slot uploads only the middle slot.
  CHECK(table.replace(b, &texture_a) == DescriptorError::none);
  range = table.dirty(DescriptorKind::texture);
  CHECK(range.first == 1);
  CHECK(range.last == 2);

  table.clear_dirty(DescriptorKind::texture);
  CHECK(table.release(a) == DescriptorError::none);
  range = table.dirty(DescriptorKind::texture);
  CHECK(range.first == 0);
  CHECK(range.last == 1);

  // Cleaning one kind leaves the other kind's window alone.
  table.clear_dirty(DescriptorKind::texture);
  DescriptorSlot buffer_slot;
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, buffer_slot) ==
        DescriptorError::none);
  CHECK(!table.dirty(DescriptorKind::texture).any());
  CHECK(table.dirty(DescriptorKind::buffer).any());
}

void test_layout_declares_once_in_order() {
  MaterialLayout layout;
  CHECK(layout.add("albedo", DescriptorKind::texture) == DescriptorError::none);
  CHECK(layout.add("normal_map", DescriptorKind::texture) == DescriptorError::none);
  CHECK(layout.add("camera", DescriptorKind::buffer) == DescriptorError::none);
  CHECK(layout.size() == 3);
  CHECK(layout.at(0).name == "albedo");
  CHECK(layout.at(2).kind == DescriptorKind::buffer);
  CHECK(layout.index_of("normal_map") == 1);
  CHECK(layout.index_of("missing") == layout.size());

  CHECK(layout.add("albedo", DescriptorKind::buffer) ==
        DescriptorError::duplicate_binding);
  CHECK(layout.size() == 3);  // failure changed nothing
}

MaterialLayout standard_layout() {
  MaterialLayout layout;
  layout.add("albedo", DescriptorKind::texture);
  layout.add("normal_map", DescriptorKind::texture);
  layout.add("camera", DescriptorKind::buffer);
  return layout;
}

void test_both_paths_see_the_same_material() {
  DescriptorTable table(DescriptorTable::Capacity{8, 4});
  DescriptorSlot albedo;
  DescriptorSlot normal;
  DescriptorSlot camera;
  CHECK(table.add(DescriptorKind::texture, &texture_a, albedo) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::texture, &texture_b, normal) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, camera) ==
        DescriptorError::none);

  const MaterialLayout layout = standard_layout();
  const AssignedDescriptor assignments[] = {
      AssignedDescriptor{"normal_map", normal},
      AssignedDescriptor{"camera", camera},
      AssignedDescriptor{"albedo", albedo},
  };

  MaterialBinding binding;
  CHECK(binding.bind(layout, table, assignments) == DescriptorError::none);
  CHECK(binding.size() == 3);
  // Authoring order decides draw order, whatever order the assignments
  // arrived in.
  CHECK(binding.name(0) == "albedo");
  CHECK(binding.name(1) == "normal_map");
  CHECK(binding.name(2) == "camera");
  CHECK(binding.kind(2) == DescriptorKind::buffer);

  // The same resolved binding serves both consumers: the bindless draw puts
  // these integers in its push constants, the fallback draw binds these
  // pointers itself. Neither the layout nor the binding code branches.
  CHECK(binding.descriptor_index(0) == albedo.index);
  CHECK(binding.descriptor_index(1) == normal.index);
  CHECK(binding.descriptor_index(2) == camera.index);
  CHECK(binding.descriptor_resource(0) == &texture_a);
  CHECK(binding.descriptor_resource(1) == &texture_b);
  CHECK(binding.descriptor_resource(2) == &camera_buffer);

  // Bindless: the mirror window covers the slots the material references.
  const auto range = table.dirty(DescriptorKind::texture);
  CHECK(range.first == 0);
  CHECK(range.last == 2);
}

void test_binding_rejects_incomplete_or_wrong_input() {
  DescriptorTable table(DescriptorTable::Capacity{2, 1});
  DescriptorSlot albedo;
  DescriptorSlot normal;
  DescriptorSlot camera;
  CHECK(table.add(DescriptorKind::texture, &texture_a, albedo) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::texture, &texture_b, normal) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, camera) ==
        DescriptorError::none);

  const MaterialLayout layout = standard_layout();
  MaterialBinding binding;

  const AssignedDescriptor unknown[] = {
      AssignedDescriptor{"shoreline", albedo},
  };
  CHECK(binding.bind(layout, table, unknown) == DescriptorError::unknown_binding);
  CHECK(binding.size() == 0);  // a failed bind leaves no partial state

  const AssignedDescriptor missing[] = {
      AssignedDescriptor{"albedo", albedo},
      AssignedDescriptor{"camera", camera},
  };
  CHECK(binding.bind(layout, table, missing) == DescriptorError::missing_binding);

  const AssignedDescriptor twice[] = {
      AssignedDescriptor{"albedo", albedo},
      AssignedDescriptor{"albedo", albedo},
      AssignedDescriptor{"camera", camera},
  };
  CHECK(binding.bind(layout, table, twice) == DescriptorError::duplicate_assignment);

  const AssignedDescriptor wrong_kind[] = {
      AssignedDescriptor{"albedo", camera},
      AssignedDescriptor{"normal_map", camera},
      AssignedDescriptor{"camera", camera},
  };
  CHECK(binding.bind(layout, table, wrong_kind) == DescriptorError::kind_mismatch);

  // A slot released after the material resolved leaves a stale handle:
  // binding it again fails instead of drawing yesterday's texture.
  CHECK(table.release(albedo) == DescriptorError::none);
  const AssignedDescriptor stale_albedo[] = {
      AssignedDescriptor{"albedo", albedo},
      AssignedDescriptor{"normal_map", normal},
      AssignedDescriptor{"camera", camera},
  };
  CHECK(binding.bind(layout, table, stale_albedo) == DescriptorError::stale_slot);
}

void test_rebind_after_replace_sees_the_new_resource() {
  DescriptorTable table(DescriptorTable::Capacity{1, 1});
  DescriptorSlot albedo;
  DescriptorSlot camera;
  CHECK(table.add(DescriptorKind::texture, &texture_a, albedo) == DescriptorError::none);
  CHECK(table.add(DescriptorKind::buffer, &camera_buffer, camera) ==
        DescriptorError::none);

  MaterialLayout layout;
  CHECK(layout.add("albedo", DescriptorKind::texture) == DescriptorError::none);
  CHECK(layout.add("camera", DescriptorKind::buffer) == DescriptorError::none);
  const AssignedDescriptor assignments[] = {
      AssignedDescriptor{"albedo", albedo},
      AssignedDescriptor{"camera", camera},
  };

  MaterialBinding binding;
  CHECK(binding.bind(layout, table, assignments) == DescriptorError::none);
  CHECK(binding.descriptor_resource(0) == &texture_a);
  const std::uint32_t index_before = binding.descriptor_index(0);

  // Streaming a new texture into the same slot is the hot path: the
  // material's integer stays, only the fallback pointer changes.
  CHECK(table.replace(albedo, &texture_c) == DescriptorError::none);
  CHECK(binding.bind(layout, table, assignments) == DescriptorError::none);
  CHECK(binding.descriptor_resource(0) == &texture_c);
  CHECK(binding.descriptor_index(0) == index_before);
}

}  // namespace

int main() {
  test_add_resolve_and_independent_kinds();
  test_capacity_is_a_hard_stop();
  test_null_resource_is_refused();
  test_release_invalidates_old_handles();
  test_replace_keeps_the_index();
  test_dirty_window_covers_exactly_the_changes();
  test_layout_declares_once_in_order();
  test_both_paths_see_the_same_material();
  test_binding_rejects_incomplete_or_wrong_input();
  test_rebind_after_replace_sees_the_new_resource();
  if (failures == 0) {
    std::fprintf(stderr, "pokox_rhi_descriptor_table_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "pokox_rhi_descriptor_table_test: %d failure(s)\n", failures);
  return 1;
}
