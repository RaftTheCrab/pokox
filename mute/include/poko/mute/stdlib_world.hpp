#pragma once

#include "poko/mute/hostcall.hpp"

#include "poko/foundation/fixed.hpp"
#include "poko/foundation/fixed_vec.hpp"

#include <cstdint>
#include <vector>

namespace poko::mute {

// MUT-43 + MUT-44 (demo subset): world/entity queries and deferred entity
// commands behind the MUT-35 hostcall boundary.
//
// Handles are (generation << 16) | (slot + 1): the first entity of the first
// generation is 0x00010001 and 0 is never issued. The generation advances every
// time a slot is released, which is what makes a stale handle fail instead of
// silently addressing whatever reused the slot.
//
// Authority policy. Queries and transform writes are the approved script
// surface; creation and removal need the Spawn capability, queries and
// transforms the Replicate capability. Transform writes never touch live state
// directly: they are queued and applied by the host in submission order at the
// tick boundary, so scripts observe one consistent world per tick and a handle
// that a queued despawn already retired is dropped rather than resurrected.
// Body positions stay ServerOwned per MUT-42 — this surface addresses scene
// entities, not replicated bodies.
//
// Determinism: queries walk slots in ascending index order, the iterator
// cursor is the matching rank (not a pointer), and flush replays the command
// buffer in order. No hashing, no clock, no allocation-dependent ordering.
enum class WorldHostcall : std::uint32_t {
  entity_count = 131,           // (tag_mask) -> matching entity count
  entity_at = 132,              // (tag_mask, rank) -> handle, or 0 when out of range
  entity_transform = 133,       // (handle, field 0..3) -> raw Q16.16 x/y/z/yaw
  entity_set_transform = 134,   // (handle, x, y, z, yaw) -> 1 queued, fails on stale handle
  entity_spawn = 135,           // (tag_mask, x, y, z) -> 1 queued (handle assigned at flush)
  entity_despawn = 136,         // (handle) -> 1 queued, fails on stale handle
};

inline constexpr std::uint32_t kWorldInvalidHandle = 0;
inline constexpr std::uint32_t kWorldMaxEntities = 1024;
inline constexpr std::uint32_t kWorldMaxPendingCommands = 256;
inline constexpr std::uint32_t kWorldMaxGeneration = 65535;

struct WorldEntity {
  std::uint32_t tag_mask = 0;
  math::FixedVec3 position{};
  math::Fixed yaw{};
  std::uint32_t generation = 1;
  bool alive = false;
};

struct WorldCommand {
  enum class Kind : std::uint8_t { spawn, despawn, set_transform };
  Kind kind = Kind::spawn;
  std::uint32_t handle = kWorldInvalidHandle;
  std::uint32_t tag_mask = 0;
  math::FixedVec3 position{};
  math::Fixed yaw{};
};

// Host-owned world the handlers close over. Entities are plain slots; the host
// owns the vector, guests only ever see integer handles.
struct WorldHostContext {
  std::vector<WorldEntity> entities;
  std::vector<WorldCommand> pending;
};

[[nodiscard]] std::uint32_t make_entity_handle(std::uint32_t slot, std::uint32_t generation) noexcept;
[[nodiscard]] bool decode_entity_handle(std::uint32_t handle, std::uint32_t* slot,
                                        std::uint32_t* generation) noexcept;

// Immediate host-side operations. These are what flush calls; scripts reach
// them only through the deferred hostcalls above.
[[nodiscard]] std::uint32_t world_spawn(WorldHostContext& ctx, std::uint32_t tag_mask,
                                        math::FixedVec3 position, math::Fixed yaw);
[[nodiscard]] bool world_despawn(WorldHostContext& ctx, std::uint32_t handle);
[[nodiscard]] bool world_write_transform(WorldHostContext& ctx, std::uint32_t handle,
                                         math::FixedVec3 position, math::Fixed yaw);
[[nodiscard]] const WorldEntity* world_find(const WorldHostContext& ctx,
                                            std::uint32_t handle) noexcept;

// Alive entities whose tag_mask contains every bit of `tag_mask` (0 matches
// all), ascending by slot. Handles are returned, not slots, so the caller can
// hand them back without learning the slot layout.
[[nodiscard]] std::uint32_t world_count(const WorldHostContext& ctx,
                                        std::uint32_t tag_mask) noexcept;
[[nodiscard]] std::vector<std::uint32_t> world_query(const WorldHostContext& ctx,
                                                     std::uint32_t tag_mask);

// Applies the pending buffer in submission order and clears it. Returns how
// many commands took effect; a command whose handle went stale earlier in the
// same flush is dropped (and not counted). When `delta` is given it is filled
// with one entry per entity the flush changed, ascending by slot, which is what
// the replication layer sends as a SNAP record.
//
// Flags combine when one flush both creates and moves an entity; an entity
// created and removed inside the same flush cancels out and produces no entry.
struct WorldDelta {
  enum Flags : std::uint8_t { created = 1, updated = 2, removed = 4 };
  struct Entry {
    std::uint32_t handle = kWorldInvalidHandle;
    std::uint32_t tag_mask = 0;
    math::FixedVec3 position{};
    math::Fixed yaw{};
    std::uint8_t flags = 0;
  };
  std::vector<Entry> entries;
};

std::size_t world_flush(WorldHostContext& ctx, WorldDelta* delta = nullptr);

[[nodiscard]] std::vector<HostcallDef> world_hostcall_defs(WorldHostContext& ctx);

}  // namespace poko::mute
