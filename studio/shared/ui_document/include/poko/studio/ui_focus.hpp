#pragma once

#include "poko/studio/ui_a11y.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// LOC-07: keyboard and gamepad navigation. The focus ring is the traversal
// order over the accessibility tree: every node with `focusable == true`, in
// document pre-order, and nothing else. The ring snapshots those ids and
// bounds at construction, so it never keeps the tree alive. A non-empty ring
// always holds focus and starts on its first node; an empty tree yields an
// empty ring with no focus. Next and previous wrap. `full_traversal` walks the
// whole order from the first node without moving the focus, and an empty ring
// returns true.
//
// `move` walks by geometry. Nodes whose centre lies strictly in the requested
// half-plane are candidates; the score is the primary-axis distance plus twice
// the secondary-axis distance, and equal scores keep the earlier pre-order
// node. When none qualifies, nodes on the boundary of the half-plane (the same
// primary-axis centre, such as coincident controls) are ranked by centre
// distance with the same tie-break; if none of those exists either, focus
// stays.
//
// `step` turns the caller's per-frame PadState into edge-triggered actions: a
// direction moves once per press, and confirm activates once per press. When
// several buttons are freshly pressed in one frame, up beats down beats left
// beats right, and the direction moves before confirm reads the focus.

enum class FocusDirection : std::uint8_t { Up, Down, Left, Right };

struct PadState {
  bool up = false;
  bool down = false;
  bool left = false;
  bool right = false;
  bool confirm = false;

  [[nodiscard]] bool operator==(const PadState&) const = default;
};

struct PadEvent {
  std::string focused_id;
  std::string activated_id;
  bool changed = false;

  [[nodiscard]] bool operator==(const PadEvent&) const = default;
};

class FocusRing {
 public:
  FocusRing() = default;
  explicit FocusRing(const A11yTree& tree);

  [[nodiscard]] std::string_view focused_id() const;
  [[nodiscard]] std::size_t size() const;
  [[nodiscard]] bool empty() const;

  [[nodiscard]] std::string_view focus_next();
  [[nodiscard]] std::string_view focus_prev();
  [[nodiscard]] bool set_focus(std::string_view id);
  [[nodiscard]] std::string_view move(FocusDirection direction);

  [[nodiscard]] PadEvent step(const PadState& state);
  [[nodiscard]] bool full_traversal() const;

 private:
  struct Entry {
    std::string id;
    LayoutRect bounds{};
  };

  static void collect(const A11yNode& node, std::vector<Entry>& out);
  [[nodiscard]] std::size_t target_index(FocusDirection direction) const;

  std::vector<Entry> entries_;
  std::size_t index_ = 0;
  PadState previous_pad_{};
};

}  // namespace poko::studio
