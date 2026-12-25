#include "poko/studio/ui_editor.hpp"

#include <algorithm>
#include <utility>

namespace poko::studio {
namespace {

std::size_t subtree_height(const Node& node) {
  std::size_t height = 0;
  for (const Node& child : node.children) height = std::max(height, subtree_height(child));
  return height + 1;
}

bool is_valid_size(const Size& size) {
  switch (size.kind) {
    case SizeKind::Fixed: return size.px >= 0;
    case SizeKind::Percent: return size.percent >= 0 && size.percent <= 100;
    case SizeKind::Fill: return true;
  }
  return false;
}

template <typename T>
const T* value_as(const PropertyValue& value) {
  return std::get_if<T>(&value);
}

PropertyValue int_of(const std::int32_t& value) { return PropertyValue{value}; }

}  // namespace

std::optional<NodePath> find_node_path(const Node& root, std::string_view id) {
  if (root.id == id) return NodePath{};
  for (std::size_t i = 0; i < root.children.size(); ++i) {
    auto child = find_node_path(root.children[i], id);
    if (!child) continue;
    child->insert(child->begin(), i);
    return child;
  }
  return std::nullopt;
}

Node* node_at(Node& root, const NodePath& path) {
  Node* node = &root;
  for (const std::size_t index : path) {
    if (index >= node->children.size()) return nullptr;
    node = &node->children[index];
  }
  return node;
}

const Node* node_at(const Node& root, const NodePath& path) {
  const Node* node = &root;
  for (const std::size_t index : path) {
    if (index >= node->children.size()) return nullptr;
    node = &node->children[index];
  }
  return node;
}

std::size_t node_count(const Node& root) {
  std::size_t count = 1;
  for (const Node& child : root.children) count += node_count(child);
  return count;
}

std::size_t tree_depth(const Node& root) {
  std::size_t depth = 0;
  for (const Node& child : root.children) depth = std::max(depth, tree_depth(child));
  return depth + 1;
}

std::vector<std::string> tree_ids(const Node& root) {
  std::vector<std::string> ids;
  ids.push_back(root.id);
  for (const Node& child : root.children) {
    std::vector<std::string> child_ids = tree_ids(child);
    ids.insert(ids.end(), child_ids.begin(), child_ids.end());
  }
  return ids;
}

bool set_node_property(Node& node, UiProperty property, const PropertyValue& value) {
  Layout& layout = node.layout;
  switch (property) {
    case UiProperty::anchor: {
      const Anchor* anchor = value_as<Anchor>(value);
      if (anchor == nullptr) return false;
      layout.anchor = *anchor;
      return true;
    }
    case UiProperty::offset_x:
    case UiProperty::offset_y: {
      const Size* size = value_as<Size>(value);
      if (size == nullptr || !is_valid_size(*size)) return false;
      (property == UiProperty::offset_x ? layout.offset.x : layout.offset.y) = *size;
      return true;
    }
    case UiProperty::width:
    case UiProperty::height: {
      const Size* size = value_as<Size>(value);
      if (size == nullptr || !is_valid_size(*size)) return false;
      (property == UiProperty::width ? layout.width : layout.height) = *size;
      return true;
    }
    case UiProperty::min_width:
    case UiProperty::min_height:
    case UiProperty::max_width:
    case UiProperty::max_height: {
      auto& slot = property == UiProperty::min_width   ? layout.min_width
                   : property == UiProperty::min_height ? layout.min_height
                   : property == UiProperty::max_width  ? layout.max_width
                                                        : layout.max_height;
      if (std::holds_alternative<std::monostate>(value)) {
        slot.reset();
        return true;
      }
      const Size* size = value_as<Size>(value);
      if (size == nullptr || !is_valid_size(*size)) return false;
      slot = *size;
      return true;
    }
    case UiProperty::padding_left:
    case UiProperty::padding_top:
    case UiProperty::padding_right:
    case UiProperty::padding_bottom: {
      const std::int32_t* number = value_as<std::int32_t>(value);
      if (number == nullptr || *number < 0) return false;
      (property == UiProperty::padding_left    ? node.style.padding.left
       : property == UiProperty::padding_top   ? node.style.padding.top
       : property == UiProperty::padding_right ? node.style.padding.right
                                               : node.style.padding.bottom) = *number;
      return true;
    }
    case UiProperty::margin_left:
    case UiProperty::margin_top:
    case UiProperty::margin_right:
    case UiProperty::margin_bottom: {
      const std::int32_t* number = value_as<std::int32_t>(value);
      if (number == nullptr || *number < 0) return false;
      (property == UiProperty::margin_left    ? node.style.margin.left
       : property == UiProperty::margin_top   ? node.style.margin.top
       : property == UiProperty::margin_right ? node.style.margin.right
                                              : node.style.margin.bottom) = *number;
      return true;
    }
    case UiProperty::nine_slice_left:
    case UiProperty::nine_slice_top:
    case UiProperty::nine_slice_right:
    case UiProperty::nine_slice_bottom: {
      const std::int32_t* number = value_as<std::int32_t>(value);
      if (number == nullptr || *number < 0) return false;
      if (!node.style.nine_slice) node.style.nine_slice.emplace();
      NineSlice& slice = *node.style.nine_slice;
      (property == UiProperty::nine_slice_left    ? slice.left
       : property == UiProperty::nine_slice_top   ? slice.top
       : property == UiProperty::nine_slice_right ? slice.right
                                                  : slice.bottom) = *number;
      return true;
    }
    case UiProperty::text:
    case UiProperty::visible: {
      const std::string* text = value_as<std::string>(value);
      if (text == nullptr) return false;
      (property == UiProperty::text ? node.text : node.visible) = *text;
      return true;
    }
    case UiProperty::columns: {
      const std::int32_t* number = value_as<std::int32_t>(value);
      if (number == nullptr || *number < 0) return false;
      node.columns = *number;
      return true;
    }
  }
  return false;
}

PropertyValue get_node_property(const Node& node, UiProperty property) {
  const Layout& layout = node.layout;
  switch (property) {
    case UiProperty::anchor: return PropertyValue{layout.anchor};
    case UiProperty::offset_x: return PropertyValue{layout.offset.x};
    case UiProperty::offset_y: return PropertyValue{layout.offset.y};
    case UiProperty::width: return PropertyValue{layout.width};
    case UiProperty::height: return PropertyValue{layout.height};
    case UiProperty::min_width:
      return layout.min_width ? PropertyValue{*layout.min_width} : PropertyValue{std::monostate{}};
    case UiProperty::min_height:
      return layout.min_height ? PropertyValue{*layout.min_height}
                               : PropertyValue{std::monostate{}};
    case UiProperty::max_width:
      return layout.max_width ? PropertyValue{*layout.max_width} : PropertyValue{std::monostate{}};
    case UiProperty::max_height:
      return layout.max_height ? PropertyValue{*layout.max_height}
                               : PropertyValue{std::monostate{}};
    case UiProperty::padding_left: return int_of(node.style.padding.left);
    case UiProperty::padding_top: return int_of(node.style.padding.top);
    case UiProperty::padding_right: return int_of(node.style.padding.right);
    case UiProperty::padding_bottom: return int_of(node.style.padding.bottom);
    case UiProperty::margin_left: return int_of(node.style.margin.left);
    case UiProperty::margin_top: return int_of(node.style.margin.top);
    case UiProperty::margin_right: return int_of(node.style.margin.right);
    case UiProperty::margin_bottom: return int_of(node.style.margin.bottom);
    case UiProperty::nine_slice_left:
      return int_of(node.style.nine_slice ? node.style.nine_slice->left : 0);
    case UiProperty::nine_slice_top:
      return int_of(node.style.nine_slice ? node.style.nine_slice->top : 0);
    case UiProperty::nine_slice_right:
      return int_of(node.style.nine_slice ? node.style.nine_slice->right : 0);
    case UiProperty::nine_slice_bottom:
      return int_of(node.style.nine_slice ? node.style.nine_slice->bottom : 0);
    case UiProperty::text: return PropertyValue{node.text};
    case UiProperty::visible: return PropertyValue{node.visible};
    case UiProperty::columns: return int_of(node.columns);
  }
  return PropertyValue{std::monostate{}};
}

void UndoStack::push(Edit edit) {
  redo_.clear();
  undo_.push_back(std::move(edit));
  if (undo_.size() > capacity_) undo_.erase(undo_.begin(), undo_.begin() + (undo_.size() - capacity_));
}

bool UndoStack::undo() {
  if (undo_.empty()) return false;
  Edit edit = std::move(undo_.back());
  undo_.pop_back();
  edit.undo();
  redo_.push_back(std::move(edit));
  return true;
}

bool UndoStack::redo() {
  if (redo_.empty()) return false;
  Edit edit = std::move(redo_.back());
  redo_.pop_back();
  edit.redo();
  undo_.push_back(std::move(edit));
  return true;
}

bool UndoStack::can_undo() const { return !undo_.empty(); }
bool UndoStack::can_redo() const { return !redo_.empty(); }
std::size_t UndoStack::size() const { return undo_.size(); }

void UndoStack::clear() {
  undo_.clear();
  redo_.clear();
}

void UndoStack::set_capacity(std::size_t capacity) {
  capacity_ = capacity;
  if (undo_.size() > capacity_) undo_.erase(undo_.begin(), undo_.begin() + (undo_.size() - capacity_));
}

std::size_t UndoStack::capacity() const { return capacity_; }

UiEditor::UiEditor(UiDocument document) : document_(std::move(document)) {}

UiDocument& UiEditor::document() { return document_; }
const UiDocument& UiEditor::document() const { return document_; }
UndoStack& UiEditor::undo_stack() { return undo_; }
const UndoStack& UiEditor::undo_stack() const { return undo_; }
bool UiEditor::undo() { return undo_.undo(); }
bool UiEditor::redo() { return undo_.redo(); }

Node* UiEditor::find(std::string_view id) {
  const auto path = find_node_path(document_.root, id);
  return path ? node_at(document_.root, *path) : nullptr;
}

std::optional<NodePath> UiEditor::path_of(std::string_view id) {
  return find_node_path(document_.root, id);
}

bool UiEditor::add_node(std::string_view parent_id, Node node) {
  const auto parent_path = path_of(parent_id);
  if (!parent_path) return false;
  if (node.id.empty() || path_of(node.id)) return false;
  if (is_locked(parent_id)) return false;
  if (parent_path->size() + subtree_height(node) > kMaxTreeDepth) return false;

  Node* parent = node_at(document_.root, *parent_path);
  const std::size_t index = parent->children.size();
  const std::string id = node.id;
  Node copy = std::move(node);

  auto apply = [this, parent_path = *parent_path, index, copy]() mutable {
    Node* target = node_at(document_.root, parent_path);
    target->children.insert(target->children.begin() + index, copy);
  };
  auto revert = [this, parent_path = *parent_path, index]() {
    Node* target = node_at(document_.root, parent_path);
    target->children.erase(target->children.begin() + index);
  };
  apply();
  undo_.push(UndoStack::Edit{"add " + id, std::move(revert), std::move(apply)});
  return true;
}

bool UiEditor::remove_node(std::string_view id) {
  const auto path = path_of(id);
  if (!path || path->empty()) return false;
  if (is_locked(id)) return false;

  NodePath parent_path(path->begin(), path->end() - 1);
  const std::size_t index = path->back();
  Node* parent = node_at(document_.root, parent_path);
  Node removed = parent->children[index];
  const std::string keep_id = removed.id;

  auto apply = [this, parent_path, index]() {
    Node* target = node_at(document_.root, parent_path);
    target->children.erase(target->children.begin() + index);
  };
  auto revert = [this, parent_path, index, removed]() {
    Node* target = node_at(document_.root, parent_path);
    target->children.insert(target->children.begin() + index, removed);
  };
  apply();
  undo_.push(UndoStack::Edit{"remove " + keep_id, std::move(revert), std::move(apply)});
  return true;
}

bool UiEditor::rename_node(std::string_view id, std::string_view new_id) {
  const auto path = path_of(id);
  if (!path) return false;
  if (new_id.empty()) return false;
  if (id == new_id) return true;
  if (is_locked(id)) return false;
  if (path_of(new_id)) return false;

  const std::string old_id(id);
  const std::string next_id(new_id);
  const NodePath node_path = *path;

  auto apply = [this, node_path, next_id]() {
    node_at(document_.root, node_path)->id = next_id;
  };
  auto revert = [this, node_path, old_id]() {
    node_at(document_.root, node_path)->id = old_id;
  };
  apply();
  undo_.push(UndoStack::Edit{"rename " + old_id + " -> " + next_id, std::move(revert),
                             std::move(apply)});
  return true;
}

bool UiEditor::reparent_node(std::string_view id, std::string_view new_parent_id) {
  const auto path = path_of(id);
  const auto new_parent_path = path_of(new_parent_id);
  if (!path || !new_parent_path || path->empty()) return false;
  if (is_locked(id) || is_locked(new_parent_id)) return false;
  // Moving a node into itself or its own subtree would detach the subtree.
  if (new_parent_path->size() >= path->size() &&
      std::equal(path->begin(), path->end(), new_parent_path->begin()))
    return false;

  Node* node = node_at(document_.root, *path);
  const NodePath old_parent_path(path->begin(), path->end() - 1);
  const std::size_t old_index = path->back();

  NodePath target_path = *new_parent_path;
  std::size_t new_index = node_at(document_.root, target_path)->children.size();
  const bool same_parent = old_parent_path == target_path;
  if (same_parent && old_index < new_index) --new_index;
  if (target_path.size() + subtree_height(*node) > kMaxTreeDepth) return false;

  const std::string moving = node->id;
  auto forward = [this, old_parent_path, old_index, target_path, new_index]() {
    Node* from = node_at(document_.root, old_parent_path);
    Node moved = std::move(from->children[old_index]);
    from->children.erase(from->children.begin() + old_index);
    Node* to = node_at(document_.root, target_path);
    to->children.insert(to->children.begin() + new_index, std::move(moved));
  };
  auto backward = [this, old_parent_path, old_index, target_path, new_index]() {
    Node* from = node_at(document_.root, target_path);
    Node moved = std::move(from->children[new_index]);
    from->children.erase(from->children.begin() + new_index);
    Node* to = node_at(document_.root, old_parent_path);
    to->children.insert(to->children.begin() + old_index, std::move(moved));
  };
  forward();
  undo_.push(
      UndoStack::Edit{"reparent " + moving, std::move(backward), std::move(forward)});
  return true;
}

bool UiEditor::set_property(std::string_view id, UiProperty property,
                            const PropertyValue& value) {
  const auto path = path_of(id);
  if (!path) return false;
  if (is_locked(id)) return false;

  Node* node = node_at(document_.root, *path);
  const PropertyValue before = get_node_property(*node, property);
  if (!set_node_property(*node, property, value)) return false;

  const PropertyValue after = get_node_property(*node, property);
  if (after == before) return true;

  const std::string target(id);
  auto apply = [this, path = *path, property, value]() {
    (void)set_node_property(*node_at(document_.root, path), property, value);
  };
  auto revert = [this, path = *path, property, before]() {
    (void)set_node_property(*node_at(document_.root, path), property, before);
  };
  undo_.push(UndoStack::Edit{"set " + target, std::move(revert), std::move(apply)});
  return true;
}

std::optional<PropertyValue> UiEditor::property(std::string_view id,
                                                UiProperty property) const {
  const auto path = find_node_path(document_.root, id);
  if (!path) return std::nullopt;
  return get_node_property(*node_at(document_.root, *path), property);
}

bool UiEditor::set_locked(std::string_view id, bool locked) {
  if (!path_of(id)) return false;
  if (locked)
    locked_.insert(std::string(id));
  else
    locked_.erase(std::string(id));
  return true;
}

bool UiEditor::is_locked(std::string_view id) const {
  return locked_.find(std::string(id)) != locked_.end();
}

}  // namespace poko::studio
