#pragma once

#include "poko/studio/ui_document.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace poko::studio {

// STU-04: the maker's tree, inspector and undo stack. Everything here is
// headless model code, like STU-02 and STU-03: the tree helpers address nodes
// by id or by an index path from the document root, the inspector reads and
// writes typed properties, and every accepted edit pushes exactly one undo
// entry so any edit sequence can be undone and redone exactly.

// Index path from the document root: {} is the root itself,
// {2, 0} is root.children[2].children[0].
using NodePath = std::vector<std::size_t>;

[[nodiscard]] std::optional<NodePath> find_node_path(const Node& root, std::string_view id);
[[nodiscard]] Node* node_at(Node& root, const NodePath& path);
[[nodiscard]] const Node* node_at(const Node& root, const NodePath& path);
[[nodiscard]] std::size_t node_count(const Node& root);
// Nodes on the longest root-to-leaf path; a lone root is depth 1.
[[nodiscard]] std::size_t tree_depth(const Node& root);
// Pre-order (document order) ids, root first.
[[nodiscard]] std::vector<std::string> tree_ids(const Node& root);

// The inspector's typed property grid. `std::monostate` clears an optional
// size (min/max); every other property is set from a typed value and rejects
// a mismatched alternative.
enum class UiProperty : std::uint8_t {
  anchor,
  offset_x,
  offset_y,
  width,
  height,
  min_width,
  min_height,
  max_width,
  max_height,
  padding_left,
  padding_top,
  padding_right,
  padding_bottom,
  margin_left,
  margin_top,
  margin_right,
  margin_bottom,
  nine_slice_left,
  nine_slice_top,
  nine_slice_right,
  nine_slice_bottom,
  text,
  visible,
  columns,
};

using PropertyValue = std::variant<std::monostate, std::int32_t, std::string, Anchor, Size>;

// Validate and apply one property to a node. Returns false (leaving the node
// untouched) on a type mismatch or an out-of-range value; negative insets and
// columns are rejected, percent sizes must stay within 0..100. Reading a
// nine-slice inset that was never set reports 0; setting one materializes the
// slice.
[[nodiscard]] bool set_node_property(Node& node, UiProperty property, const PropertyValue& value);
[[nodiscard]] PropertyValue get_node_property(const Node& node, UiProperty property);

// LIFO edit history. `push` clears the redo tail; edits beyond `capacity`
// fall off the oldest end. Each edit carries its own undo and redo closures,
// so undo restores the document bit-exactly.
class UndoStack {
 public:
  struct Edit {
    std::string label;
    std::function<void()> undo;
    std::function<void()> redo;
  };

  void push(Edit edit);
  [[nodiscard]] bool undo();
  [[nodiscard]] bool redo();
  [[nodiscard]] bool can_undo() const;
  [[nodiscard]] bool can_redo() const;
  [[nodiscard]] std::size_t size() const;
  void clear();
  void set_capacity(std::size_t capacity);
  [[nodiscard]] std::size_t capacity() const;

 private:
  std::vector<Edit> undo_;
  std::vector<Edit> redo_;
  std::size_t capacity_ = 4096;
};

// The editor model the maker's tree and inspector panels bind to: it owns the
// document, the lock set and the undo stack. Locks are editor state, not
// document state: a locked node rejects rename, property, add-child, remove
// and reparent edits but is not part of document equality. Tree depth is
// capped at the plan's 32.
class UiEditor {
 public:
  static constexpr std::size_t kMaxTreeDepth = kMaxUiTreeDepth;

  explicit UiEditor(UiDocument document = {});

  [[nodiscard]] UiDocument& document();
  [[nodiscard]] const UiDocument& document() const;
  [[nodiscard]] UndoStack& undo_stack();
  [[nodiscard]] const UndoStack& undo_stack() const;
  [[nodiscard]] bool undo();
  [[nodiscard]] bool redo();

  // All of these return false and leave the document untouched when an id is
  // unknown, the target is locked, an id would be duplicated or emptied, or
  // the move would exceed kMaxTreeDepth. An accepted edit pushes one undo
  // entry; a property write that changes nothing pushes none.
  bool add_node(std::string_view parent_id, Node node);
  bool remove_node(std::string_view id);
  bool rename_node(std::string_view id, std::string_view new_id);
  bool reparent_node(std::string_view id, std::string_view new_parent_id);
  bool set_property(std::string_view id, UiProperty property, const PropertyValue& value);
  [[nodiscard]] std::optional<PropertyValue> property(std::string_view id,
                                                      UiProperty property) const;

  bool set_locked(std::string_view id, bool locked);
  [[nodiscard]] bool is_locked(std::string_view id) const;

 private:
  Node* find(std::string_view id);
  std::optional<NodePath> path_of(std::string_view id);

  UiDocument document_;
  UndoStack undo_;
  std::set<std::string> locked_;
};

}  // namespace poko::studio
