#pragma once

#include "poko/foundation/fixed.hpp"
#include "poko/scene/scene.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::scene {

// Spec 27 runtime half: the document is the bytes, this is the live scene.
// Entities keep the document's parent-before-child order, so a dense index is
// both iteration order and a valid transform order (spec 21 "ECS": ascending
// index iteration, structural changes deferred to a tick boundary).
//
// Transform composition follows the wire format: local TRS per entity, world =
// parent world * local, computed once in parent_before_child_order. A local
// rotation is Euler radians applied yaw, then pitch, then roll. Parent scale
// scales a child's translation and scale but not its rotation (the usual
// no-shear convention), so non-uniform parent scale cannot tilt a child.

// Component bits forming an archetype signature.
enum class Component : std::uint32_t {
  none = 0,
  transform = 1u << 0,
  mesh = 1u << 1,
  rule = 1u << 2,
  prefab = 1u << 3,
};

constexpr std::uint32_t bits(Component value) noexcept {
  return static_cast<std::uint32_t>(value);
}
constexpr Component operator|(Component a, Component b) noexcept {
  return static_cast<Component>(bits(a) | bits(b));
}
constexpr Component operator&(Component a, Component b) noexcept {
  return static_cast<Component>(bits(a) & bits(b));
}
constexpr bool has(Component signature, Component bit) noexcept {
  return (bits(signature) & bits(bit)) != 0;
}

// Asset keys are interned per name, so every reference to one mesh shares a
// handle. Handles are (generation << 16) | (slot + 1); releasing the last
// reference retires the slot and bumps its generation, so a stale handle fails
// instead of addressing the slot's next tenant (same scheme as MUT-43's entity
// handles).
inline constexpr std::size_t kMaxAssets = 4096;

struct AssetHandle {
  std::uint32_t value = 0;

  constexpr bool valid() const noexcept { return value != 0; }
  constexpr bool operator==(const AssetHandle&) const = default;
};

class AssetTable {
 public:
  // Interns `key` and adds one reference. The same live key always returns the
  // same handle; an empty key or a full table returns an invalid handle.
  [[nodiscard]] AssetHandle acquire(std::string_view key);

  // Drops one reference. Returns false for a stale or unknown handle.
  bool release(AssetHandle handle);

  // References held by a live handle, 0 otherwise.
  [[nodiscard]] std::uint32_t refcount(AssetHandle handle) const noexcept;
  // Key of a live handle, empty otherwise.
  [[nodiscard]] std::string_view key(AssetHandle handle) const noexcept;
  [[nodiscard]] std::size_t live() const noexcept { return live_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return kMaxAssets; }

 private:
  struct Slot {
    std::string key;
    std::uint32_t refs = 0;
    std::uint16_t generation = 0;
  };

  [[nodiscard]] const Slot* live_slot(AssetHandle handle) const noexcept;
  [[nodiscard]] Slot* live_slot(AssetHandle handle) noexcept;

  std::vector<Slot> slots_;
  std::vector<std::uint32_t> free_slots_;
  std::unordered_map<std::string, std::uint32_t> lookup_;  // key -> slot
  std::size_t live_ = 0;
};

// Row-major 3x3 rotation in Q16.16. Mat4 waits for the render path; a scene
// only needs the basis and the translation to place a child.
struct Fixed3 {
  math::Fixed m[3][3] = {{math::Fixed::one(), math::Fixed::zero(), math::Fixed::zero()},
                         {math::Fixed::zero(), math::Fixed::one(), math::Fixed::zero()},
                         {math::Fixed::zero(), math::Fixed::zero(), math::Fixed::one()}};

  [[nodiscard]] static Fixed3 identity() noexcept { return Fixed3{}; }
  [[nodiscard]] static Fixed3 from_euler(const math::FixedVec3& rotation) noexcept;

  bool operator==(const Fixed3&) const = default;
};

// world = R * v.
[[nodiscard]] math::FixedVec3 transform_point(const Fixed3& rotation, const math::FixedVec3& v) noexcept;
[[nodiscard]] Fixed3 multiply(const Fixed3& a, const Fixed3& b) noexcept;

struct WorldTransform {
  math::FixedVec3 translation{};
  Fixed3 rotation{};
  math::FixedVec3 scale = math::FixedVec3::one();

  // parent world * local, with the no-shear convention above.
  [[nodiscard]] static WorldTransform compose(const WorldTransform& parent,
                                              const Transform& local) noexcept;

  bool operator==(const WorldTransform&) const = default;
};

struct EntityView {
  std::uint32_t id = 0;
  std::uint32_t parent = 0;  // 0 = no parent
  Component components = Component::none;
  AssetHandle mesh;  // invalid unless Component::mesh is set
};

inline constexpr std::size_t kNoIndex = static_cast<std::size_t>(-1);

struct ArchetypeRange {
  Component signature = Component::none;
  std::vector<std::uint32_t> ids;  // ascending dense index
};

class World;

struct BuiltWorld;

// A world owns exactly the asset references it acquired: one per mesh entity,
// released when the world dies. That keeps rebuilds (a flush per tick) from
// inflating a key's refcount, and makes refcount() mean "loaders plus live
// worlds" again. Owning a table pointer is why a world moves but never copies.
class World {
 public:
  World() noexcept = default;
  World(World&& other) noexcept;
  World& operator=(World&& other) noexcept;
  ~World();

  World(const World&) = delete;
  World& operator=(const World&) = delete;

  // Builds archetypes, hierarchy and world transforms from `document`, and
  // acquires one asset reference per mesh entity. Fails (and leaves an empty
  // world) when the document has no entities for its ids, a cycle, or an
  // unresolvable parent — invariants load() already rejects.
  [[nodiscard]] static BuiltWorld build(const Document& document, AssetTable& assets);

  [[nodiscard]] std::size_t entity_count() const noexcept { return views_.size(); }
  // Dense index in parent-before-child order.
  [[nodiscard]] const EntityView& at(std::size_t index) const noexcept { return views_[index]; }
  [[nodiscard]] const EntityView* find(std::uint32_t id) const noexcept;
  // Same id, by dense index; kMaxEntities (an invalid index) when absent.
  [[nodiscard]] std::size_t index_of(std::uint32_t id) const noexcept;

  // World transform at a dense index; identity when nothing in the chain sets
  // one. Index must be below entity_count().
  [[nodiscard]] const WorldTransform& world_transform(std::size_t index) const noexcept {
    return world_[index];
  }
  [[nodiscard]] const WorldTransform* world_transform_of(std::uint32_t id) const noexcept;

  // Entities sharing `signature` exactly, in ascending dense-index order.
  [[nodiscard]] std::span<const std::uint32_t> archetype(Component signature) const noexcept;

 private:
  void take(World&& other) noexcept;
  void release_assets() noexcept;

  AssetTable* assets_ = nullptr;  // where views_.mesh references came from
  std::vector<EntityView> views_;
  std::vector<WorldTransform> world_;
  std::unordered_map<std::uint32_t, std::size_t> index_;
  std::vector<ArchetypeRange> archetypes_;
};

struct BuiltWorld {
  World world;
  std::error_code error;  // empty on success
  std::string detail;
};

// Structural edits are queued and applied in submission order at a tick
// boundary, then the world is rebuilt once (spec 21 "deferred structural
// changes"). A command that cannot apply is dropped and counted, never applied
// partially.
class CommandBuffer {
 public:
  bool spawn(Entity entity);  // id must be nonzero; duplicate ids are rejected at flush
  bool despawn(std::uint32_t id);
  bool reparent(std::uint32_t id, std::uint32_t parent);  // parent 0 detaches

  [[nodiscard]] std::size_t size() const noexcept { return commands_.size(); }
  void clear() noexcept { commands_.clear(); }

  struct Applied {
    World world;
    std::size_t applied = 0;
    std::size_t rejected = 0;
    std::error_code error;
    std::string detail;
  };

  // Applies the queue to `document` (which is edited in place), rebuilds
  // `world`, and clears the queue. `rejected` counts commands whose target was
  // missing, whose spawn duplicated an id, or whose reparent would cycle.
  [[nodiscard]] Applied flush(Document& document, AssetTable& assets);

 private:
  enum class Kind : std::uint8_t { spawn, despawn, reparent };
  struct Command {
    Kind kind = Kind::spawn;
    std::uint32_t id = 0;
    std::uint32_t parent = 0;
    Entity entity;
  };

  std::vector<Command> commands_;
};

}  // namespace poko::scene
