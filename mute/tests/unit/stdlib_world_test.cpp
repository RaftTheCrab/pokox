// MUT-43 + MUT-44: world/entity hostcalls — filters, handle generations,
// deferred ordering and the capability split.
#include "poko/mute/stdlib_world.hpp"

#include "poko/mute/declaration.hpp"
#include "poko/mute/emit.hpp"
#include "poko/mute/lower.hpp"
#include "poko/mute/register_vm.hpp"

#include <array>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

namespace poko::mute {
namespace {
int failures = 0;
#define CHECK(cond)                                                \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);  \
      ++failures;                                                   \
    }                                                               \
  } while (0)

math::Fixed raw(std::int32_t v) { return math::Fixed::from_raw(v); }

math::FixedVec3 at(std::int32_t x, std::int32_t y, std::int32_t z) {
  return math::FixedVec3{raw(x), raw(y), raw(z)};
}

bool failed(const HostcallResult& r) {
  return std::holds_alternative<HostcallError>(r) &&
         std::get<HostcallError>(r).code == HostcallErrorCode::failed;
}

std::int32_t integer(const HostcallResult& r) {
  return std::holds_alternative<std::int32_t>(r) ? std::get<std::int32_t>(r) : -1;
}
}  // namespace

int test_world_hostcalls() {
  // Handle layout: slot 0 generation 1 is 0x00010001, and 0 is never issued.
  {
    CHECK(make_entity_handle(0, 1) == 0x00010001u);
    CHECK(make_entity_handle(1, 1) == 0x00010002u);
    CHECK(make_entity_handle(0, 2) == 0x00020001u);
    CHECK(make_entity_handle(0, 0) == kWorldInvalidHandle);
    CHECK(make_entity_handle(kWorldMaxEntities, 1) == kWorldInvalidHandle);
    std::uint32_t slot = 99;
    std::uint32_t generation = 99;
    CHECK(decode_entity_handle(0x00010001u, &slot, &generation));
    CHECK(slot == 0 && generation == 1);
    CHECK(!decode_entity_handle(kWorldInvalidHandle, &slot, &generation));
    CHECK(!decode_entity_handle(0x00020000u, &slot, &generation));  // slot bits zero
  }

  WorldHostContext ctx;
  const std::uint32_t enemy = 1u << 0;
  const std::uint32_t pickup = 1u << 1;
  const std::uint32_t both = enemy | pickup;

  const std::uint32_t e0 = world_spawn(ctx, enemy, at(1, 0, 0), raw(0));
  const std::uint32_t e1 = world_spawn(ctx, pickup, at(2, 0, 0), raw(0));
  const std::uint32_t e2 = world_spawn(ctx, both, at(3, 0, 0), raw(0));
  CHECK(e0 != kWorldInvalidHandle && e1 != kWorldInvalidHandle && e2 != kWorldInvalidHandle);

  // Filtered queries: ascending slots, mask is "contains all bits".
  CHECK(world_count(ctx, enemy) == 2);
  CHECK(world_count(ctx, pickup) == 2);
  CHECK(world_count(ctx, both) == 1);
  CHECK(world_count(ctx, 0) == 3);
  CHECK((world_query(ctx, enemy) == std::vector<std::uint32_t>{e0, e2}));
  CHECK((world_query(ctx, pickup) == std::vector<std::uint32_t>{e1, e2}));
  CHECK((world_query(ctx, 1u << 4).empty()));

  // Stale handles: despawn retires the handle and bumps the slot generation.
  CHECK(world_despawn(ctx, e1));
  CHECK(world_find(ctx, e1) == nullptr);
  CHECK(!world_despawn(ctx, e1));
  CHECK(!world_write_transform(ctx, e1, at(0, 0, 0), raw(0)));
  const std::uint32_t reused = world_spawn(ctx, pickup, at(4, 0, 0), raw(0));
  CHECK(reused != kWorldInvalidHandle);
  CHECK(reused != e1);
  CHECK(decode_entity_handle(reused, nullptr, nullptr));
  CHECK(world_find(ctx, reused) != nullptr);
  CHECK(world_find(ctx, e1) == nullptr);

  // A slot at the generation ceiling retires instead of reissuing a handle a
  // script may still hold from an earlier tick.
  {
    WorldHostContext ceiling;
    const std::uint32_t nearly_dead = world_spawn(ceiling, enemy, at(0, 0, 0), raw(0));
    ceiling.entities[0].generation = kWorldMaxGeneration;
    const std::uint32_t last = make_entity_handle(0, kWorldMaxGeneration);
    CHECK(world_despawn(ceiling, last));
    CHECK(world_find(ceiling, nearly_dead) == nullptr);
    const std::uint32_t after_ceiling = world_spawn(ceiling, enemy, at(1, 0, 0), raw(0));
    CHECK(after_ceiling != kWorldInvalidHandle);
    CHECK(after_ceiling != nearly_dead);
    CHECK(after_ceiling != last);
  }

  // Deferred writes: the immediate helper mutates, a queued command does not
  // until the host flushes.
  {
    WorldHostContext dctx;
    const std::uint32_t h = world_spawn(dctx, enemy, at(1, 2, 3), raw(4));
    CHECK(world_write_transform(dctx, h, at(5, 6, 7), raw(8)));
    CHECK(world_find(dctx, h)->position.x.raw() == 5);
    CHECK(world_find(dctx, h)->yaw.raw() == 8);
    dctx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::set_transform,
                                        .handle = h,
                                        .position = at(9, 0, 0),
                                        .yaw = raw(1)});
    CHECK(world_find(dctx, h)->position.x.raw() == 5);  // queued, not applied
    CHECK(world_flush(dctx) == 1);
    CHECK(world_find(dctx, h)->position.x.raw() == 9);
    CHECK(world_find(dctx, h)->yaw.raw() == 1);
    CHECK(dctx.pending.empty());
  }

  WorldHostContext table_ctx;
  const std::uint32_t target = world_spawn(table_ctx, enemy, at(1, 0, 0), raw(0));
  const std::vector<HostcallDef> defs = world_hostcall_defs(table_ctx);
  HostcallTable table;
  for (const HostcallDef& def : defs) CHECK(table.add(def) == HostcallTable::AddError::ok);
  CHECK(table.size() == 6);
  CHECK(table.find(static_cast<std::uint32_t>(WorldHostcall::entity_count)) != nullptr);

  // Capabilities: queries and transforms need Replicate, creation and removal
  // additionally need Spawn.
  {
    const std::vector<std::uint32_t> replicate_only =
        unauthorized_hostcalls(table, capability_replicate);
    CHECK(replicate_only.size() == 2);
    const std::vector<std::uint32_t> none = unauthorized_hostcalls(table, 0);
    CHECK(none.size() == 6);
    const std::vector<std::uint32_t> both_caps =
        unauthorized_hostcalls(table, capability_replicate | capability_spawn);
    CHECK(both_caps.empty());
  }

  const HostcallDef* count = table.find(static_cast<std::uint32_t>(WorldHostcall::entity_count));
  const HostcallDef* at_def = table.find(static_cast<std::uint32_t>(WorldHostcall::entity_at));
  const HostcallDef* transform =
      table.find(static_cast<std::uint32_t>(WorldHostcall::entity_transform));
  const HostcallDef* set_transform =
      table.find(static_cast<std::uint32_t>(WorldHostcall::entity_set_transform));
  const HostcallDef* spawn = table.find(static_cast<std::uint32_t>(WorldHostcall::entity_spawn));
  const HostcallDef* despawn =
      table.find(static_cast<std::uint32_t>(WorldHostcall::entity_despawn));
  CHECK(count && count->capabilities == capability_replicate);
  CHECK(spawn && spawn->capabilities == capability_spawn);
  CHECK(despawn && despawn->capabilities == capability_spawn);
  CHECK(set_transform && set_transform->capabilities == capability_replicate);

  // Count and rank queries through the boundary.
  {
    std::array<std::int32_t, 1> args{static_cast<std::int32_t>(enemy)};
    CHECK(integer(count->handler(args)) == 1);
    std::array<std::int32_t, 2> rank_args{1, 0};
    CHECK(integer(at_def->handler(rank_args)) == static_cast<std::int32_t>(target));
    rank_args = {1, 1};
    CHECK(integer(at_def->handler(rank_args)) == static_cast<std::int32_t>(kWorldInvalidHandle));
    rank_args = {1, -1};
    CHECK(failed(at_def->handler(rank_args)));
    std::array<std::int32_t, 1> wrong_arity{1};
    CHECK(failed(at_def->handler(wrong_arity)));
  }

  // Deferred transform through the boundary: read is stable until flush.
  {
    std::array<std::int32_t, 5> args{static_cast<std::int32_t>(target), 5 * 65536, 6 * 65536,
                                     7 * 65536, 0};
    CHECK(integer(set_transform->handler(args)) == 1);
    std::array<std::int32_t, 2> read{static_cast<std::int32_t>(target), 0};
    CHECK(integer(transform->handler(read)) == 1);  // spawn raw(1)
    CHECK(world_flush(table_ctx) == 1);
    read = {static_cast<std::int32_t>(target), 0};
    CHECK(integer(transform->handler(read)) == 5 * 65536);
    read = {static_cast<std::int32_t>(target), 3};
    CHECK(integer(transform->handler(read)) == 0);
    read = {static_cast<std::int32_t>(target), 4};
    CHECK(failed(transform->handler(read)));
  }

  // Spawn through the boundary is deferred too: nothing is visible until flush.
  {
    const std::uint32_t before = world_count(table_ctx, 1u);
    std::array<std::int32_t, 4> args{1, 9 * 65536, 0, 0};
    CHECK(integer(spawn->handler(args)) == 1);
    CHECK(world_count(table_ctx, 1u) == before);
    CHECK(world_flush(table_ctx) == 1);
    CHECK(world_count(table_ctx, 1u) == before + 1);
    const std::vector<std::uint32_t> hits = world_query(table_ctx, 1u);
    CHECK(hits.size() == before + 1);
    CHECK(world_find(table_ctx, hits.back())->position.x.raw() == 9 * 65536);
  }

  // Deferred ordering: a despawn earlier in the buffer retires the handle, so
  // the transform queued after it is dropped rather than resurrecting it.
  {
    WorldHostContext octx;
    const std::uint32_t h = world_spawn(octx, 1u, at(1, 1, 1), raw(0));
    octx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::despawn, .handle = h});
    octx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::set_transform,
                                        .handle = h,
                                        .position = at(2, 2, 2)});
    CHECK(world_flush(octx) == 1);
    CHECK(world_find(octx, h) == nullptr);
    CHECK(world_count(octx, 0) == 0);
  }

  // Stale handles fail at the boundary instead of queuing.
  {
    std::array<std::int32_t, 5> args{static_cast<std::int32_t>(target), 0, 0, 0, 0};
    CHECK(integer(despawn->handler(std::array<std::int32_t, 1>{
        static_cast<std::int32_t>(target)})) == 1);
    CHECK(world_flush(table_ctx) == 1);
    CHECK(failed(set_transform->handler(args)));
    std::array<std::int32_t, 1> one{static_cast<std::int32_t>(target)};
    CHECK(failed(despawn->handler(one)));
    std::array<std::int32_t, 2> read{static_cast<std::int32_t>(target), 0};
    CHECK(failed(transform->handler(read)));
  }

  // Command buffer and entity caps: the 257th queued command fails.
  {
    WorldHostContext cctx;
    const std::uint32_t h = world_spawn(cctx, 1u, at(0, 0, 0), raw(0));
    const std::vector<HostcallDef> cdefs = world_hostcall_defs(cctx);
    HostcallTable ctable;
    for (const HostcallDef& def : cdefs) {
      CHECK(ctable.add(def) == HostcallTable::AddError::ok);
    }
    const HostcallDef* cset = ctable.find(
        static_cast<std::uint32_t>(WorldHostcall::entity_set_transform));
    std::array<std::int32_t, 5> args{static_cast<std::int32_t>(h), 0, 0, 0, 0};
    for (std::uint32_t i = 0; i < kWorldMaxPendingCommands; ++i)
      CHECK(integer(cset->handler(args)) == 1);
    CHECK(failed(cset->handler(args)));
    CHECK(world_flush(cctx) == kWorldMaxPendingCommands);

    WorldHostContext full;
    std::uint32_t last = kWorldInvalidHandle;
    for (std::uint32_t i = 0; i < kWorldMaxEntities; ++i) {
      last = world_spawn(full, 1u, at(0, 0, 0), raw(0));
      CHECK(last != kWorldInvalidHandle);
    }
    CHECK(world_spawn(full, 1u, at(0, 0, 0), raw(0)) == kWorldInvalidHandle);
    CHECK(world_count(full, 1u) == kWorldMaxEntities);
  }

  // Replication delta: one entry per changed entity, ascending by slot, with
  // the merged flags and the pre-despawn transform carried through.
  {
    WorldHostContext rctx;
    const std::uint32_t first = world_spawn(rctx, 1u, at(1, 1, 1), raw(0));
    const std::uint32_t second = world_spawn(rctx, 2u, at(2, 2, 2), raw(0));
    rctx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::set_transform,
                                        .handle = second,
                                        .position = at(9, 9, 9),
                                        .yaw = raw(9)});
    rctx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::set_transform,
                                        .handle = first,
                                        .position = at(5, 5, 5)});
    rctx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::spawn,
                                        .tag_mask = 4u,
                                        .position = at(7, 7, 7)});
    WorldDelta delta;
    CHECK(world_flush(rctx, &delta) == 3);
    CHECK(delta.entries.size() == 3);
    if (delta.entries.size() == 3) {
      CHECK(delta.entries[0].handle == first);
      CHECK(delta.entries[0].flags == WorldDelta::updated);
      CHECK(delta.entries[0].position.x.raw() == 5);
      CHECK(delta.entries[1].handle == second);
      CHECK(delta.entries[1].flags == WorldDelta::updated);
      CHECK(delta.entries[1].yaw.raw() == 9);
      CHECK(delta.entries[2].flags == WorldDelta::created);
      CHECK(delta.entries[2].tag_mask == 4u);
      CHECK(delta.entries[2].position.x.raw() == 7);
    }

    // Removal reports the handle and the last transform the client knew.
    WorldDelta removal;
    rctx.pending.push_back(WorldCommand{.kind = WorldCommand::Kind::despawn, .handle = first});
    CHECK(world_flush(rctx, &removal) == 1);
    CHECK(removal.entries.size() == 1);
    if (removal.entries.size() == 1) {
      CHECK(removal.entries[0].handle == first);
      CHECK(removal.entries[0].flags == WorldDelta::removed);
      CHECK(removal.entries[0].position.x.raw() == 5);
    }
    CHECK(world_find(rctx, first) == nullptr);

    // An empty buffer produces an empty delta.
    WorldDelta none;
    CHECK(world_flush(rctx, &none) == 0);
    CHECK(none.entries.empty());
  }

  return failures;
}

// A script names the world surface with `host` declarations, so a Mute
// function reaches the same handlers the host registered. The first pass
// queues a spawn, the host flushes it, and a second pass reads the transform
// back through the query hostcalls.
int test_world_script_binding() {
  WorldHostContext ctx;
  HostcallTable table;
  for (const auto& def : world_hostcall_defs(ctx)) CHECK(table.add(def) == HostcallTable::AddError::ok);
  CHECK(table.size() == 6);

  const std::string src =
      "host 135 entity_spawn(tag_mask: i32, x: i32, y: i32, z: i32) -> i32\n"
      "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
      "host 133 entity_transform(handle: i32, field: i32) -> i32\n"
      "fn spawn_one() -> i32 {\n"
      "  entity_spawn(4, 131072, 0, 0);\n"
      "  return 1;\n"
      "}\n"
      "fn read_x() -> i32 {\n"
      "  let h = entity_at(4, 0);\n"
      "  if h == 0 { return -1; }\n"
      "  return entity_transform(h, 0);\n"
      "}\n";

  auto parsed = parse_declarations(src);
  const auto* ast = std::get_if<DeclarationAst>(&parsed);
  CHECK(ast != nullptr);
  if (!ast) return failures;

  auto lowered = lower_module(*ast);
  for (const auto& d : lowered.diagnostics) std::fprintf(stderr, "lower: %s\n", d.detail.c_str());
  CHECK(lowered.ok());
  CHECK(lowered.module.hostcalls.size() == 3);
  CHECK(lowered.module.functions.size() == 2);
  if (!lowered.ok() || lowered.module.functions.size() != 2) return failures;

  auto ver = verify(lowered.module);
  CHECK(ver.ok());
  auto emitted = emit_bytecode(lowered.module);
  CHECK(emitted.ok());
  if (!emitted.ok() || emitted.functions.size() != 2) return failures;

  VmEnvironment env;
  env.capabilities = capability_all;
  env.hostcalls = &table;
  const VmModule module{emitted.functions, emitted.capabilities};

  auto spawned = run_register_module(module, 0, {}, 100'000, &env);
  CHECK(std::holds_alternative<std::int32_t>(spawned));
  CHECK(std::holds_alternative<std::int32_t>(spawned) && std::get<std::int32_t>(spawned) == 1);
  CHECK(ctx.pending.size() == 1);

  WorldDelta delta;
  CHECK(world_flush(ctx, &delta) == 1);
  CHECK(delta.entries.size() == 1);
  if (delta.entries.size() == 1) {
    CHECK(delta.entries[0].flags == WorldDelta::created);
    CHECK(delta.entries[0].tag_mask == 4u);
    CHECK(delta.entries[0].position.x.raw() == 131072);
  }

  auto read_back = run_register_module(module, 1, {}, 100'000, &env);
  CHECK(std::holds_alternative<std::int32_t>(read_back) && std::get<std::int32_t>(read_back) == 131072);
  return failures;
}

}  // namespace poko::mute

int main() {
  return poko::mute::test_world_hostcalls() + poko::mute::test_world_script_binding();
}
