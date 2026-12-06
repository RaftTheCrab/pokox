// MUT-43 + MUT-44 (demo subset): world/entity queries and deferred entity
// commands as hostcalls.
#include "poko/mute/stdlib_world.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

namespace poko::mute {
namespace {

constexpr std::uint32_t kSlotMask = 0xFFFFu;

bool matches(const WorldEntity& entity, std::uint32_t tag_mask) noexcept {
  return entity.alive && (entity.tag_mask & tag_mask) == tag_mask;
}

WorldEntity* find_slot(WorldHostContext& ctx, std::uint32_t handle) noexcept {
  std::uint32_t slot = 0;
  std::uint32_t generation = 0;
  if (!decode_entity_handle(handle, &slot, &generation)) return nullptr;
  if (slot >= ctx.entities.size()) return nullptr;
  WorldEntity& entity = ctx.entities[slot];
  if (!entity.alive || entity.generation != generation) return nullptr;
  return &entity;
}

}  // namespace

std::uint32_t make_entity_handle(std::uint32_t slot, std::uint32_t generation) noexcept {
  if (slot >= kWorldMaxEntities || generation == 0 || generation > kWorldMaxGeneration)
    return kWorldInvalidHandle;
  return (generation << 16) | (slot + 1);
}

bool decode_entity_handle(std::uint32_t handle, std::uint32_t* slot,
                          std::uint32_t* generation) noexcept {
  if (handle == kWorldInvalidHandle) return false;
  const std::uint32_t low = handle & kSlotMask;
  const std::uint32_t gen = handle >> 16;
  if (low == 0 || gen == 0) return false;
  if (slot) *slot = low - 1;
  if (generation) *generation = gen;
  return true;
}

std::uint32_t world_spawn(WorldHostContext& ctx, std::uint32_t tag_mask,
                          math::FixedVec3 position, math::Fixed yaw) {
  for (std::size_t i = 0; i < ctx.entities.size(); ++i) {
    WorldEntity& entity = ctx.entities[i];
    // A slot whose generation ran out stays retired: its handles can never be
    // reissued, so reuse would make two live handles indistinguishable.
    if (entity.alive || entity.generation >= kWorldMaxGeneration) continue;
    entity.alive = true;
    entity.tag_mask = tag_mask;
    entity.position = position;
    entity.yaw = yaw;
    return make_entity_handle(static_cast<std::uint32_t>(i), entity.generation);
  }
  if (ctx.entities.size() >= kWorldMaxEntities) return kWorldInvalidHandle;
  WorldEntity entity;
  entity.alive = true;
  entity.tag_mask = tag_mask;
  entity.position = position;
  entity.yaw = yaw;
  ctx.entities.push_back(entity);
  return make_entity_handle(static_cast<std::uint32_t>(ctx.entities.size() - 1),
                            entity.generation);
}

bool world_despawn(WorldHostContext& ctx, std::uint32_t handle) {
  WorldEntity* entity = find_slot(ctx, handle);
  if (entity == nullptr) return false;
  entity->alive = false;
  if (entity->generation < kWorldMaxGeneration) ++entity->generation;
  return true;
}

bool world_write_transform(WorldHostContext& ctx, std::uint32_t handle,
                           math::FixedVec3 position, math::Fixed yaw) {
  WorldEntity* entity = find_slot(ctx, handle);
  if (entity == nullptr) return false;
  entity->position = position;
  entity->yaw = yaw;
  return true;
}

const WorldEntity* world_find(const WorldHostContext& ctx, std::uint32_t handle) noexcept {
  std::uint32_t slot = 0;
  std::uint32_t generation = 0;
  if (!decode_entity_handle(handle, &slot, &generation)) return nullptr;
  if (slot >= ctx.entities.size()) return nullptr;
  const WorldEntity& entity = ctx.entities[slot];
  if (!entity.alive || entity.generation != generation) return nullptr;
  return &entity;
}

std::uint32_t world_count(const WorldHostContext& ctx, std::uint32_t tag_mask) noexcept {
  std::uint32_t count = 0;
  for (const WorldEntity& entity : ctx.entities)
    if (matches(entity, tag_mask)) ++count;
  return count;
}

std::vector<std::uint32_t> world_query(const WorldHostContext& ctx, std::uint32_t tag_mask) {
  std::vector<std::uint32_t> handles;
  handles.reserve(ctx.entities.size());
  for (std::size_t i = 0; i < ctx.entities.size(); ++i) {
    const WorldEntity& entity = ctx.entities[i];
    if (!matches(entity, tag_mask)) continue;
    handles.push_back(make_entity_handle(static_cast<std::uint32_t>(i), entity.generation));
  }
  return handles;
}

std::size_t world_flush(WorldHostContext& ctx, WorldDelta* delta) {
  std::size_t applied = 0;
  std::vector<WorldDelta::Entry> entries;
  std::unordered_map<std::uint32_t, std::size_t> index_by_handle;
  const auto entry_for = [&entries, &index_by_handle](std::uint32_t handle) -> WorldDelta::Entry* {
    const auto found = index_by_handle.find(handle);
    return found == index_by_handle.end() ? nullptr : &entries[found->second];
  };
  for (const WorldCommand& command : ctx.pending) {
    switch (command.kind) {
      case WorldCommand::Kind::spawn: {
        const std::uint32_t handle =
            world_spawn(ctx, command.tag_mask, command.position, command.yaw);
        if (handle == kWorldInvalidHandle) break;
        ++applied;
        if (delta != nullptr) {
          index_by_handle.emplace(handle, entries.size());
          entries.push_back(WorldDelta::Entry{handle, command.tag_mask, command.position,
                                              command.yaw, WorldDelta::created});
        }
        break;
      }
      case WorldCommand::Kind::despawn: {
        const WorldEntity* entity = world_find(ctx, command.handle);
        if (entity == nullptr) break;
        const std::uint32_t tag_mask = entity->tag_mask;
        const math::FixedVec3 position = entity->position;
        const math::Fixed yaw = entity->yaw;
        if (!world_despawn(ctx, command.handle)) break;
        ++applied;
        if (delta != nullptr) {
          // A spawn and its despawn inside one flush cancel: the client never
          // had to learn the entity existed.
          WorldDelta::Entry* existing = entry_for(command.handle);
          if (existing != nullptr) {
            existing->flags = 0;
          } else {
            entries.push_back(WorldDelta::Entry{command.handle, tag_mask, position, yaw,
                                                WorldDelta::removed});
          }
        }
        break;
      }
      case WorldCommand::Kind::set_transform: {
        const WorldEntity* entity = world_find(ctx, command.handle);
        if (entity == nullptr) break;
        const std::uint32_t tag_mask = entity->tag_mask;
        if (!world_write_transform(ctx, command.handle, command.position, command.yaw)) break;
        ++applied;
        if (delta != nullptr) {
          WorldDelta::Entry* existing = entry_for(command.handle);
          if (existing != nullptr) {
            existing->position = command.position;
            existing->yaw = command.yaw;
            existing->flags =
                static_cast<std::uint8_t>(existing->flags | WorldDelta::updated);
          } else {
            index_by_handle.emplace(command.handle, entries.size());
            entries.push_back(WorldDelta::Entry{command.handle, tag_mask, command.position,
                                                command.yaw, WorldDelta::updated});
          }
        }
        break;
      }
    }
  }
  ctx.pending.clear();
  if (delta != nullptr) {
    delta->entries.clear();
    delta->entries.reserve(entries.size());
    for (const WorldDelta::Entry& entry : entries)
      if (entry.flags != 0) delta->entries.push_back(entry);
    std::sort(delta->entries.begin(), delta->entries.end(),
              [](const WorldDelta::Entry& a, const WorldDelta::Entry& b) {
                std::uint32_t slot_a = 0, gen_a = 0, slot_b = 0, gen_b = 0;
                const bool ok_a = decode_entity_handle(a.handle, &slot_a, &gen_a);
                const bool ok_b = decode_entity_handle(b.handle, &slot_b, &gen_b);
                if (ok_a != ok_b) return ok_a;  // live handles sort before invalid ones
                if (slot_a != slot_b) return slot_a < slot_b;
                return gen_a < gen_b;
              });
  }
  return applied;
}

std::vector<HostcallDef> world_hostcall_defs(WorldHostContext& ctx) {
  std::vector<HostcallDef> defs;
  defs.reserve(6);
  const auto fail = []() -> HostcallResult {
    return HostcallResult{HostcallError{HostcallErrorCode::failed}};
  };
  const auto queue_full = [&fail](const WorldHostContext& c) {
    return c.pending.size() >= kWorldMaxPendingCommands;
  };

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_count),
      .version = 1,
      .params = {HostType::integer},
      .result = HostType::integer,
      .capabilities = capability_replicate,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (a.size() != 1) return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        return HostcallResult{static_cast<std::int32_t>(
            world_count(ctx, static_cast<std::uint32_t>(a[0])))};
      }});

  // The cursor is the rank within the filtered, ascending-order result, so
  // repeated calls with the same arguments cannot skip or repeat an entity.
  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_at),
      .version = 1,
      .params = {HostType::integer, HostType::integer},
      .result = HostType::integer,
      .capabilities = capability_replicate,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (a.size() != 2 || a[1] < 0)
          return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const std::uint32_t tag_mask = static_cast<std::uint32_t>(a[0]);
        std::size_t remaining = static_cast<std::size_t>(a[1]);
        for (std::size_t i = 0; i < ctx.entities.size(); ++i) {
          const WorldEntity& entity = ctx.entities[i];
          if (!matches(entity, tag_mask)) continue;
          if (remaining-- == 0) {
            return HostcallResult{static_cast<std::int32_t>(make_entity_handle(
                static_cast<std::uint32_t>(i), entity.generation))};
          }
        }
        return HostcallResult{static_cast<std::int32_t>(kWorldInvalidHandle)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_transform),
      .version = 1,
      .params = {HostType::integer, HostType::integer},
      .result = HostType::integer,
      .capabilities = capability_replicate,
      .handler = [&ctx](HostcallArgs a) -> HostcallResult {
        if (a.size() != 2 || a[1] < 0 || a[1] > 3)
          return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const WorldEntity* entity =
            world_find(ctx, static_cast<std::uint32_t>(a[0]));
        if (entity == nullptr) return HostcallResult{HostcallError{HostcallErrorCode::failed}};
        const math::Fixed value = a[1] == 3 ? entity->yaw
                                            : entity->position[static_cast<std::size_t>(a[1])];
        return HostcallResult{value.raw()};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_set_transform),
      .version = 1,
      .params = {HostType::integer, HostType::integer, HostType::integer, HostType::integer,
                 HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_replicate,
      .handler = [&ctx, &fail, &queue_full](HostcallArgs a) -> HostcallResult {
        if (a.size() != 5) return fail();
        if (world_find(ctx, static_cast<std::uint32_t>(a[0])) == nullptr) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(WorldCommand{
            .kind = WorldCommand::Kind::set_transform,
            .handle = static_cast<std::uint32_t>(a[0]),
            .position = math::FixedVec3{math::Fixed::from_raw(a[1]),
                                        math::Fixed::from_raw(a[2]),
                                        math::Fixed::from_raw(a[3])},
            .yaw = math::Fixed::from_raw(a[4])});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_spawn),
      .version = 1,
      .params = {HostType::integer, HostType::integer, HostType::integer, HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_spawn,
      .handler = [&ctx, &fail, &queue_full](HostcallArgs a) -> HostcallResult {
        if (a.size() != 4) return fail();
        const std::uint32_t tag_mask = static_cast<std::uint32_t>(a[0]);
        if (world_count(ctx, tag_mask) >= kWorldMaxEntities) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(WorldCommand{
            .kind = WorldCommand::Kind::spawn,
            .tag_mask = tag_mask,
            .position = math::FixedVec3{math::Fixed::from_raw(a[1]),
                                        math::Fixed::from_raw(a[2]),
                                        math::Fixed::from_raw(a[3])}});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  defs.push_back(HostcallDef{
      .id = static_cast<std::uint32_t>(WorldHostcall::entity_despawn),
      .version = 1,
      .params = {HostType::integer},
      .result = HostType::boolean,
      .capabilities = capability_spawn,
      .handler = [&ctx, &fail, &queue_full](HostcallArgs a) -> HostcallResult {
        if (a.size() != 1) return fail();
        if (world_find(ctx, static_cast<std::uint32_t>(a[0])) == nullptr) return fail();
        if (queue_full(ctx)) return fail();
        ctx.pending.push_back(WorldCommand{
            .kind = WorldCommand::Kind::despawn,
            .handle = static_cast<std::uint32_t>(a[0])});
        return HostcallResult{static_cast<std::int32_t>(1)};
      }});

  return defs;
}

}  // namespace poko::mute
