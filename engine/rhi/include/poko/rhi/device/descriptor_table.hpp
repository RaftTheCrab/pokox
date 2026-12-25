#pragma once
// Bindless descriptors with a per-draw fallback (ENG-42). On Vulkan where
// bindless is supported the renderer mirrors one large descriptor set for
// textures and one for buffers, and a draw names its resources by stable
// integer slot. On the OpenGL fallback there is no bindless set: the draw
// binds the resources it uses into a traditional per-draw descriptor set.
// The material must not know which one is running, so both paths are served
// by the same description:
//
//   - DescriptorTable maps stable integer slots to resources. Slot indices
//     never move and a released index is reused only under a new
//     generation, so a handle taken before the release stops resolving
//     instead of silently aliasing the resource that took its place.
//     Texture and buffer slots are separate index spaces, matching the two
//     bindless sets.
//   - MaterialLayout declares the bindings once, in authoring order.
//   - MaterialBinding resolves one material's slots against a table and
//     fills both representations: the integer the bindless path puts in
//     push constants, and the resource pointer the fallback path binds per
//     draw. Validation is identical on both paths, so material code does
//     not branch on the backend.
//
// The table owns no GPU object: resources are opaque pointers, which is
// what makes slot reuse, generation staleness and the bindless upload
// window testable without a device.
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::rhi {

enum class DescriptorKind : std::uint8_t {
  texture,
  buffer,
};

enum class DescriptorError : std::uint8_t {
  none,
  null_resource,        // add/replace with a null resource pointer
  capacity_exhausted,   // no index left in that kind's set
  invalid_slot,         // index out of range or the slot is not live
  stale_slot,           // slot no longer resolves: released, out of range on
                        // resolve, or an old generation
  duplicate_binding,    // the layout already declares that name
  unknown_binding,      // an assignment names no declared binding
  duplicate_assignment, // one binding assigned twice
  kind_mismatch,        // slot kind differs from the declared kind
  missing_binding,      // a declared binding has no assignment
};

// Index 0xFFFFFFFF is reserved so a default-constructed handle can never
// collide with a live slot.
inline constexpr std::uint32_t kInvalidDescriptorIndex = 0xFFFFFFFFu;

struct DescriptorSlot {
  DescriptorKind kind = DescriptorKind::texture;
  std::uint32_t index = kInvalidDescriptorIndex;
  std::uint32_t generation = 0;

  [[nodiscard]] bool valid() const noexcept { return index != kInvalidDescriptorIndex; }
  friend bool operator==(const DescriptorSlot&, const DescriptorSlot&) = default;
};

class DescriptorTable final {
 public:
  // Capacity per kind: the size of the bindless set the renderer mirrors.
  struct Capacity {
    std::uint32_t textures = 0;
    std::uint32_t buffers = 0;
  };

  explicit DescriptorTable(Capacity capacity) noexcept;

  [[nodiscard]] std::uint32_t capacity(DescriptorKind kind) const noexcept;
  [[nodiscard]] std::uint32_t in_use(DescriptorKind kind) const noexcept;
  // One past the highest index ever handed out: the mirror set keeps this
  // size across releases, so a shader's slot never moves.
  [[nodiscard]] std::uint32_t span(DescriptorKind kind) const noexcept;

  // Register a resource. On success the slot is live and the mirror marks
  // it dirty. A null resource or a full set fails and changes nothing.
  DescriptorError add(DescriptorKind kind, void* resource, DescriptorSlot& out) noexcept;

  // Point a live slot at a different resource. Index and generation are
  // unchanged, so materials already holding the integer keep working.
  DescriptorError replace(DescriptorSlot slot, void* resource) noexcept;

  // Release a live slot: the index returns to the free list and the entry's
  // generation is bumped, so handles taken before the release go stale.
  DescriptorError release(DescriptorSlot slot) noexcept;

  // The resource a slot points at, or nullptr for an out-of-range, free or
  // stale slot. A stale slot and a free slot are indistinguishable to the
  // reader on purpose: neither may be dereferenced.
  [[nodiscard]] void* resolve(DescriptorSlot slot) const noexcept;

  // Half-open [first, last) window of indices changed since the last
  // clear_dirty(kind); first == last means the mirror is current and the
  // bindless update can be skipped.
  struct DirtyRange {
    std::uint32_t first = 0;
    std::uint32_t last = 0;

    [[nodiscard]] bool any() const noexcept { return first != last; }
  };

  [[nodiscard]] DirtyRange dirty(DescriptorKind kind) const noexcept;
  void clear_dirty(DescriptorKind kind) noexcept;

 private:
  struct Entry {
    void* resource = nullptr;
    std::uint32_t generation = 0;  // 0 = never used
  };

  struct Pool {
    std::uint32_t capacity = 0;
    std::uint32_t next_index = 0;
    std::uint32_t live = 0;
    std::vector<Entry> entries;
    std::vector<std::uint32_t> free_indices;  // LIFO reuse
    DirtyRange dirty;
  };

  static Pool make_pool(std::uint32_t capacity);
  static Pool& select(Pool& textures, Pool& buffers, DescriptorKind kind) noexcept;
  static const Pool& select(const Pool& textures, const Pool& buffers,
                            DescriptorKind kind) noexcept;
  // Range, liveness and generation checks shared by replace() and release().
  [[nodiscard]] DescriptorError check_handle(const Pool& pool,
                                             DescriptorSlot slot) const noexcept;
  static void mark_dirty(Pool& pool, std::uint32_t index) noexcept;

  Pool textures_;
  Pool buffers_;
};

struct MaterialBindingDecl {
  std::string name;
  DescriptorKind kind = DescriptorKind::texture;
};

// The material's descriptor surface, declared once and shared by both
// paths. Authoring order is the draw order every consumer sees.
class MaterialLayout final {
 public:
  // Appends a declaration. A repeated name fails and changes nothing.
  DescriptorError add(std::string name, DescriptorKind kind);

  [[nodiscard]] std::size_t size() const noexcept { return decls_.size(); }
  [[nodiscard]] const MaterialBindingDecl& at(std::size_t index) const noexcept;
  // Position of a declared binding, or size() when the name is unknown.
  [[nodiscard]] std::size_t index_of(std::string_view name) const noexcept;

 private:
  std::vector<MaterialBindingDecl> decls_;
};

struct AssignedDescriptor {
  std::string_view name;  // must name a declared binding
  DescriptorSlot slot;
};

class MaterialBinding final {
 public:
  MaterialBinding() = default;

  // Resolve assignments against a layout and a live table. Every declared
  // binding must be assigned exactly once, to a live slot of the declared
  // kind. On any error the binding is left empty: a failed material cannot
  // draw with half its descriptors pointing at yesterday's resources.
  DescriptorError bind(const MaterialLayout& layout, const DescriptorTable& table,
                       std::span<const AssignedDescriptor> assignments);

  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
  [[nodiscard]] std::string_view name(std::size_t index) const noexcept;
  [[nodiscard]] DescriptorKind kind(std::size_t index) const noexcept;
  // Bindless: the integer the material puts in its push constants.
  [[nodiscard]] std::uint32_t descriptor_index(std::size_t index) const noexcept;
  // Fallback: the resource the draw binds into its per-draw set.
  [[nodiscard]] void* descriptor_resource(std::size_t index) const noexcept;

 private:
  struct Entry {
    std::string name;
    DescriptorKind kind = DescriptorKind::texture;
    DescriptorSlot slot;
    void* resource = nullptr;
  };

  std::vector<Entry> entries_;
};

}  // namespace poko::rhi
