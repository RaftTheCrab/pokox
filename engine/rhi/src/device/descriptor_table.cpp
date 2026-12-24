#include "poko/rhi/device/descriptor_table.hpp"

#include <algorithm>
#include <utility>

namespace poko::rhi {

namespace {

std::uint32_t capacity_of(DescriptorTable::Capacity capacity,
                          DescriptorKind kind) noexcept {
  return kind == DescriptorKind::texture ? capacity.textures : capacity.buffers;
}

}  // namespace

DescriptorTable::Pool DescriptorTable::make_pool(std::uint32_t capacity) {
  Pool pool;
  pool.capacity = capacity;
  pool.entries.resize(capacity);
  return pool;
}

DescriptorTable::DescriptorTable(Capacity capacity) noexcept
    : textures_(make_pool(capacity.textures)),
      buffers_(make_pool(capacity.buffers)) {}

DescriptorTable::Pool& DescriptorTable::select(Pool& textures, Pool& buffers,
                                               DescriptorKind kind) noexcept {
  return kind == DescriptorKind::texture ? textures : buffers;
}

const DescriptorTable::Pool& DescriptorTable::select(const Pool& textures,
                                                     const Pool& buffers,
                                                     DescriptorKind kind) noexcept {
  return kind == DescriptorKind::texture ? textures : buffers;
}

std::uint32_t DescriptorTable::capacity(DescriptorKind kind) const noexcept {
  return select(textures_, buffers_, kind).capacity;
}

std::uint32_t DescriptorTable::in_use(DescriptorKind kind) const noexcept {
  return select(textures_, buffers_, kind).live;
}

std::uint32_t DescriptorTable::span(DescriptorKind kind) const noexcept {
  return select(textures_, buffers_, kind).next_index;
}

void DescriptorTable::mark_dirty(Pool& pool, std::uint32_t index) noexcept {
  if (!pool.dirty.any()) {
    pool.dirty.first = index;
    pool.dirty.last = index + 1;
    return;
  }
  pool.dirty.first = std::min(pool.dirty.first, index);
  pool.dirty.last = std::max(pool.dirty.last, index + 1);
}

DescriptorError DescriptorTable::add(DescriptorKind kind, void* resource,
                                     DescriptorSlot& out) noexcept {
  if (resource == nullptr) {
    return DescriptorError::null_resource;
  }
  Pool& pool = select(textures_, buffers_, kind);
  if (pool.live >= pool.capacity) {
    return DescriptorError::capacity_exhausted;
  }

  std::uint32_t index = kInvalidDescriptorIndex;
  if (!pool.free_indices.empty()) {
    index = pool.free_indices.back();
    pool.free_indices.pop_back();
  } else {
    index = pool.next_index;
    pool.next_index = index + 1;
  }

  Entry& entry = pool.entries[index];
  if (entry.generation == 0) {
    entry.generation = 1;  // fresh index; releases bump from here
  }
  entry.resource = resource;
  ++pool.live;
  mark_dirty(pool, index);

  out = DescriptorSlot{kind, index, entry.generation};
  return DescriptorError::none;
}

DescriptorError DescriptorTable::check_handle(const Pool& pool,
                                              DescriptorSlot slot) const noexcept {
  if (slot.index >= pool.capacity) {
    return DescriptorError::invalid_slot;
  }
  const Entry& entry = pool.entries[slot.index];
  if (entry.resource == nullptr) {
    return DescriptorError::invalid_slot;
  }
  if (entry.generation != slot.generation) {
    return DescriptorError::stale_slot;
  }
  return DescriptorError::none;
}

DescriptorError DescriptorTable::replace(DescriptorSlot slot,
                                         void* resource) noexcept {
  if (resource == nullptr) {
    return DescriptorError::null_resource;
  }
  Pool& pool = select(textures_, buffers_, slot.kind);
  const DescriptorError check = check_handle(pool, slot);
  if (check != DescriptorError::none) {
    return check;
  }
  pool.entries[slot.index].resource = resource;
  mark_dirty(pool, slot.index);
  return DescriptorError::none;
}

DescriptorError DescriptorTable::release(DescriptorSlot slot) noexcept {
  Pool& pool = select(textures_, buffers_, slot.kind);
  const DescriptorError check = check_handle(pool, slot);
  if (check != DescriptorError::none) {
    return check;
  }
  Entry& entry = pool.entries[slot.index];
  entry.resource = nullptr;
  ++entry.generation;  // handles taken before this release go stale
  --pool.live;
  pool.free_indices.push_back(slot.index);
  mark_dirty(pool, slot.index);
  return DescriptorError::none;
}

void* DescriptorTable::resolve(DescriptorSlot slot) const noexcept {
  if (!slot.valid()) {
    return nullptr;
  }
  const Pool& pool = select(textures_, buffers_, slot.kind);
  if (slot.index >= pool.capacity) {
    return nullptr;
  }
  const Entry& entry = pool.entries[slot.index];
  if (entry.resource == nullptr || entry.generation != slot.generation) {
    return nullptr;
  }
  return entry.resource;
}

DescriptorTable::DirtyRange DescriptorTable::dirty(DescriptorKind kind) const noexcept {
  return select(textures_, buffers_, kind).dirty;
}

void DescriptorTable::clear_dirty(DescriptorKind kind) noexcept {
  select(textures_, buffers_, kind).dirty = DirtyRange{};
}

DescriptorError MaterialLayout::add(std::string name, DescriptorKind kind) {
  for (const MaterialBindingDecl& decl : decls_) {
    if (decl.name == name) {
      return DescriptorError::duplicate_binding;
    }
  }
  decls_.push_back(MaterialBindingDecl{std::move(name), kind});
  return DescriptorError::none;
}

const MaterialBindingDecl& MaterialLayout::at(std::size_t index) const noexcept {
  return decls_[index];
}

std::size_t MaterialLayout::index_of(std::string_view name) const noexcept {
  for (std::size_t i = 0; i < decls_.size(); ++i) {
    if (decls_[i].name == name) {
      return i;
    }
  }
  return decls_.size();
}

DescriptorError MaterialBinding::bind(
    const MaterialLayout& layout, const DescriptorTable& table,
    std::span<const AssignedDescriptor> assignments) {
  std::vector<Entry> resolved(layout.size());
  std::vector<bool> assigned(layout.size(), false);

  for (const AssignedDescriptor& assigned_desc : assignments) {
    const std::size_t position = layout.index_of(assigned_desc.name);
    if (position == layout.size()) {
      return DescriptorError::unknown_binding;
    }
    if (assigned[position]) {
      return DescriptorError::duplicate_assignment;
    }
    const MaterialBindingDecl& decl = layout.at(position);
    if (assigned_desc.slot.kind != decl.kind) {
      return DescriptorError::kind_mismatch;
    }
    void* resource = table.resolve(assigned_desc.slot);
    if (resource == nullptr) {
      return DescriptorError::stale_slot;
    }
    assigned[position] = true;
    resolved[position] = Entry{decl.name, decl.kind, assigned_desc.slot, resource};
  }

  for (bool covered : assigned) {
    if (!covered) {
      return DescriptorError::missing_binding;
    }
  }

  entries_ = std::move(resolved);
  return DescriptorError::none;
}

std::string_view MaterialBinding::name(std::size_t index) const noexcept {
  return entries_[index].name;
}

DescriptorKind MaterialBinding::kind(std::size_t index) const noexcept {
  return entries_[index].kind;
}

std::uint32_t MaterialBinding::descriptor_index(std::size_t index) const noexcept {
  return entries_[index].slot.index;
}

void* MaterialBinding::descriptor_resource(std::size_t index) const noexcept {
  return entries_[index].resource;
}

}  // namespace poko::rhi
