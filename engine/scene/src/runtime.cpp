#include "poko/scene/runtime.hpp"

#include <algorithm>
#include <utility>

#include "poko/foundation/fixed.hpp"

namespace poko::scene {
namespace {

using math::Fixed;
using math::FixedVec3;

FixedVec3 hadamard(FixedVec3 a, FixedVec3 b) noexcept {
  return FixedVec3{a.x * b.x, a.y * b.y, a.z * b.z};
}

}  // namespace

// --- assets -----------------------------------------------------------------

const AssetTable::Slot* AssetTable::live_slot(AssetHandle handle) const noexcept {
  if (!handle.valid()) return nullptr;
  const std::uint32_t slot = (handle.value & 0xffffu) - 1u;
  const auto generation = static_cast<std::uint16_t>(handle.value >> 16);
  if (slot >= slots_.size()) return nullptr;
  const Slot& entry = slots_[slot];
  if (entry.refs == 0 || entry.generation != generation) return nullptr;
  return &entry;
}

AssetTable::Slot* AssetTable::live_slot(AssetHandle handle) noexcept {
  return const_cast<Slot*>(std::as_const(*this).live_slot(handle));
}

AssetHandle AssetTable::acquire(std::string_view key) {
  if (key.empty()) return {};
  if (const auto found = lookup_.find(std::string(key)); found != lookup_.end()) {
    Slot& slot = slots_[found->second];
    ++slot.refs;
    return AssetHandle{(static_cast<std::uint32_t>(slot.generation) << 16) |
                       (found->second + 1u)};
  }
  if (live_ == kMaxAssets) return {};
  std::uint32_t index = 0;
  if (!free_slots_.empty()) {
    index = free_slots_.back();
    free_slots_.pop_back();
    slots_[index].key.assign(key);
    slots_[index].refs = 1;
  } else {
    index = static_cast<std::uint32_t>(slots_.size());
    slots_.push_back(Slot{std::string(key), 1, 0});
  }
  lookup_.emplace(std::string(key), index);
  ++live_;
  return AssetHandle{(static_cast<std::uint32_t>(slots_[index].generation) << 16) |
                     (index + 1u)};
}

bool AssetTable::release(AssetHandle handle) {
  Slot* slot = live_slot(handle);
  if (slot == nullptr) return false;
  if (--slot->refs != 0) return true;
  lookup_.erase(slot->key);
  slot->key.clear();
  ++slot->generation;
  const std::uint32_t index = static_cast<std::uint32_t>(slot - slots_.data());
  free_slots_.push_back(index);
  --live_;
  return true;
}

std::uint32_t AssetTable::refcount(AssetHandle handle) const noexcept {
  const Slot* slot = live_slot(handle);
  return slot == nullptr ? 0u : slot->refs;
}

std::string_view AssetTable::key(AssetHandle handle) const noexcept {
  const Slot* slot = live_slot(handle);
  return slot == nullptr ? std::string_view{} : std::string_view(slot->key);
}

// --- transforms -------------------------------------------------------------

Fixed3 Fixed3::from_euler(const FixedVec3& rotation) noexcept {
  const Fixed cy = math::cos(rotation.x);
  const Fixed sy = math::sin(rotation.x);
  const Fixed cp = math::cos(rotation.y);
  const Fixed sp = math::sin(rotation.y);
  const Fixed cr = math::cos(rotation.z);
  const Fixed sr = math::sin(rotation.z);

  // Rz(roll) * Rx(pitch) * Ry(yaw): the angles apply yaw first, then pitch,
  // then roll, as the wire format documents.
  Fixed3 out;
  out.m[0][0] = cr * cy - sr * sp * sy;
  out.m[0][1] = -sr * cp;
  out.m[0][2] = cr * sy + sr * sp * cy;
  out.m[1][0] = sr * cy + cr * sp * sy;
  out.m[1][1] = cr * cp;
  out.m[1][2] = sr * sy - cr * sp * cy;
  out.m[2][0] = -cp * sy;
  out.m[2][1] = sp;
  out.m[2][2] = cp * cy;
  return out;
}

FixedVec3 transform_point(const Fixed3& rotation, const FixedVec3& v) noexcept {
  const auto dot = [&rotation, &v](int row) noexcept {
    return rotation.m[row][0] * v.x + rotation.m[row][1] * v.y +
           rotation.m[row][2] * v.z;
  };
  return FixedVec3{dot(0), dot(1), dot(2)};
}

Fixed3 multiply(const Fixed3& a, const Fixed3& b) noexcept {
  Fixed3 out;
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) {
      out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] +
                    a.m[r][2] * b.m[2][c];
    }
  }
  return out;
}

WorldTransform WorldTransform::compose(const WorldTransform& parent,
                                       const Transform& local) noexcept {
  WorldTransform out;
  out.rotation = multiply(parent.rotation, Fixed3::from_euler(local.rotation));
  out.translation =
      parent.translation + transform_point(parent.rotation, hadamard(parent.scale, local.translation));
  out.scale = hadamard(parent.scale, local.scale);
  return out;
}

// --- world ------------------------------------------------------------------

World::World(World&& other) noexcept { take(std::move(other)); }

World& World::operator=(World&& other) noexcept {
  if (this != &other) {
    release_assets();
    take(std::move(other));
  }
  return *this;
}

World::~World() { release_assets(); }

void World::take(World&& other) noexcept {
  assets_ = other.assets_;
  views_ = std::move(other.views_);
  world_ = std::move(other.world_);
  index_ = std::move(other.index_);
  archetypes_ = std::move(other.archetypes_);
  other.assets_ = nullptr;
  other.views_.clear();
}

void World::release_assets() noexcept {
  if (assets_ != nullptr) {
    for (const EntityView& view : views_) {
      if (view.mesh.valid()) assets_->release(view.mesh);
    }
  }
  assets_ = nullptr;
  views_.clear();
}

BuiltWorld World::build(const Document& document, AssetTable& assets) {
  BuiltWorld out;
  const std::vector<std::uint32_t> order = parent_before_child_order(document);
  if (!document.entities.empty() && order.empty()) {
    out.error = make_error_code(Errc::invalid_field);
    out.detail = "entities: hierarchy has a cycle or an unresolvable parent";
    return out;
  }

  World& world = out.world;
  world.assets_ = &assets;
  const std::size_t count = order.size();
  world.views_.resize(count);
  world.world_.assign(count, WorldTransform{});
  world.index_.reserve(count);

  std::unordered_map<std::uint32_t, const Entity*> by_id;
  by_id.reserve(document.entities.size());
  for (const Entity& entity : document.entities) by_id.emplace(entity.id, &entity);

  for (std::size_t i = 0; i < count; ++i) world.index_.emplace(order[i], i);

  for (std::size_t i = 0; i < count; ++i) {
    const Entity& entity = *by_id.at(order[i]);
    EntityView& view = world.views_[i];
    view.id = entity.id;
    view.parent = entity.parent.value_or(0);
    if (entity.transform) view.components = view.components | Component::transform;
    if (entity.mesh) view.components = view.components | Component::mesh;
    if (entity.rule) view.components = view.components | Component::rule;
    if (entity.prefab_cid) view.components = view.components | Component::prefab;
    if (entity.mesh) view.mesh = assets.acquire(*entity.mesh);

    const auto parent_it =
        entity.parent ? world.index_.find(*entity.parent) : world.index_.end();
    if (parent_it == world.index_.end()) {
      world.world_[i] = entity.transform ? WorldTransform::compose(WorldTransform{}, *entity.transform)
                                         : WorldTransform{};
    } else {
      const WorldTransform& parent_world = world.world_[parent_it->second];
      world.world_[i] = entity.transform ? WorldTransform::compose(parent_world, *entity.transform)
                                         : parent_world;
    }
  }

  // Archetypes in ascending signature order, rows in ascending dense index.
  for (std::size_t i = 0; i < count; ++i) {
    const Component signature = world.views_[i].components;
    auto found = std::find_if(world.archetypes_.begin(), world.archetypes_.end(),
                              [signature](const ArchetypeRange& range) {
                                return range.signature == signature;
                              });
    if (found == world.archetypes_.end()) {
      world.archetypes_.push_back(ArchetypeRange{signature, {}});
      found = std::prev(world.archetypes_.end());
    }
    found->ids.push_back(static_cast<std::uint32_t>(i));
  }
  std::sort(world.archetypes_.begin(), world.archetypes_.end(),
            [](const ArchetypeRange& a, const ArchetypeRange& b) {
              return bits(a.signature) < bits(b.signature);
            });
  return out;
}

const EntityView* World::find(std::uint32_t id) const noexcept {
  const auto found = index_.find(id);
  return found == index_.end() ? nullptr : &views_[found->second];
}

std::size_t World::index_of(std::uint32_t id) const noexcept {
  const auto found = index_.find(id);
  return found == index_.end() ? kNoIndex : found->second;
}

const WorldTransform* World::world_transform_of(std::uint32_t id) const noexcept {
  const auto found = index_.find(id);
  return found == index_.end() ? nullptr : &world_[found->second];
}

std::span<const std::uint32_t> World::archetype(Component signature) const noexcept {
  for (const ArchetypeRange& range : archetypes_) {
    if (range.signature == signature) return range.ids;
  }
  return {};
}
// --- deferred structural changes --------------------------------------------

bool CommandBuffer::spawn(Entity entity) {
  if (entity.id == 0) return false;
  Command command;
  command.kind = Kind::spawn;
  command.id = entity.id;
  command.entity = std::move(entity);
  commands_.push_back(std::move(command));
  return true;
}

bool CommandBuffer::despawn(std::uint32_t id) {
  if (id == 0) return false;
  Command command;
  command.kind = Kind::despawn;
  command.id = id;
  commands_.push_back(command);
  return true;
}

bool CommandBuffer::reparent(std::uint32_t id, std::uint32_t parent) {
  if (id == 0) return false;
  Command command;
  command.kind = Kind::reparent;
  command.id = id;
  command.parent = parent;
  commands_.push_back(command);
  return true;
}

CommandBuffer::Applied CommandBuffer::flush(Document& document, AssetTable& assets) {
  Applied out;
  auto find_entity = [&document](std::uint32_t id) -> Entity* {
    const auto it = std::lower_bound(
        document.entities.begin(), document.entities.end(), id,
        [](const Entity& entity, std::uint32_t value) { return entity.id < value; });
    return (it != document.entities.end() && it->id == id) ? &*it : nullptr;
  };

  for (const Command& command : commands_) {
    switch (command.kind) {
      case Kind::spawn: {
        if (find_entity(command.id) != nullptr ||
            document.entities.size() >= kMaxEntities) {
          ++out.rejected;
          break;
        }
        if (command.entity.parent && find_entity(*command.entity.parent) == nullptr) {
          ++out.rejected;
          break;
        }
        Entity entity = command.entity;
        const auto where = std::lower_bound(
            document.entities.begin(), document.entities.end(), entity.id,
            [](const Entity& existing, std::uint32_t value) { return existing.id < value; });
        document.entities.insert(where, std::move(entity));
        ++out.applied;
        break;
      }
      case Kind::despawn: {
        Entity* entity = find_entity(command.id);
        if (entity == nullptr) {
          ++out.rejected;
          break;
        }
        const std::optional<std::uint32_t> grandparent = entity->parent;
        for (Entity& other : document.entities) {
          if (other.parent && *other.parent == command.id) other.parent = grandparent;
        }
        const auto id = entity->id;
        const auto where = std::lower_bound(
            document.entities.begin(), document.entities.end(), id,
            [](const Entity& existing, std::uint32_t value) { return existing.id < value; });
        document.entities.erase(where);
        if (document.root == id) {
          document.root = grandparent.value_or(0);
          if (document.root == 0 && !document.entities.empty()) {
            document.root = document.entities.front().id;
          }
        }
        ++out.applied;
        break;
      }
      case Kind::reparent: {
        Entity* entity = find_entity(command.id);
        if (entity == nullptr) {
          ++out.rejected;
          break;
        }
        if (command.parent != 0) {
          if (find_entity(command.parent) == nullptr) {
            ++out.rejected;
            break;
          }
          // Walking up from the new parent must not reach the entity itself.
          std::uint32_t cursor = command.parent;
          std::size_t guard = 0;
          bool cycle = false;
          while (cursor != 0 && guard++ <= document.entities.size()) {
            if (cursor == command.id) {
              cycle = true;
              break;
            }
            const Entity* parent = find_entity(cursor);
            cursor = parent != nullptr && parent->parent ? *parent->parent : 0;
          }
          if (cycle) {
            ++out.rejected;
            break;
          }
        }
        entity->parent = command.parent == 0 ? std::nullopt
                                             : std::optional<std::uint32_t>(command.parent);
        ++out.applied;
        break;
      }
    }
  }
  commands_.clear();

  BuiltWorld built = World::build(document, assets);
  out.world = std::move(built.world);
  out.error = built.error;
  out.detail = std::move(built.detail);
  return out;
}

}  // namespace poko::scene
