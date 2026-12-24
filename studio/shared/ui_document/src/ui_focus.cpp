#include "poko/studio/ui_focus.hpp"

#include <cmath>

namespace poko::studio {

void FocusRing::collect(const A11yNode& node, std::vector<Entry>& out) {
  if (node.focusable) out.push_back(Entry{node.id, node.bounds});
  for (const A11yNode& child : node.children) collect(child, out);
}

FocusRing::FocusRing(const A11yTree& tree) {
  if (tree.root.has_value()) collect(*tree.root, entries_);
}

std::string_view FocusRing::focused_id() const {
  return entries_.empty() ? std::string_view{} : std::string_view{entries_[index_].id};
}

std::size_t FocusRing::size() const { return entries_.size(); }

bool FocusRing::empty() const { return entries_.empty(); }

std::string_view FocusRing::focus_next() {
  if (!entries_.empty()) index_ = (index_ + 1) % entries_.size();
  return focused_id();
}

std::string_view FocusRing::focus_prev() {
  if (!entries_.empty()) index_ = (index_ + entries_.size() - 1) % entries_.size();
  return focused_id();
}

bool FocusRing::set_focus(std::string_view id) {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (std::string_view{entries_[i].id} == id) {
      index_ = i;
      return true;
    }
  }
  return false;
}

std::size_t FocusRing::target_index(FocusDirection direction) const {
  if (entries_.empty()) return index_;

  const LayoutRect& from = entries_[index_].bounds;
  const double from_x = from.x + from.w / 2.0;
  const double from_y = from.y + from.h / 2.0;
  std::size_t strict_best = index_;
  double strict_score = 0.0;
  std::size_t boundary_best = index_;
  double boundary_distance = 0.0;

  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (i == index_) continue;
    const LayoutRect& bounds = entries_[i].bounds;
    const double x = bounds.x + bounds.w / 2.0;
    const double y = bounds.y + bounds.h / 2.0;
    double primary = 0.0;
    double secondary = 0.0;
    switch (direction) {
      case FocusDirection::Up:
        primary = from_y - y;
        secondary = std::abs(x - from_x);
        break;
      case FocusDirection::Down:
        primary = y - from_y;
        secondary = std::abs(x - from_x);
        break;
      case FocusDirection::Left:
        primary = from_x - x;
        secondary = std::abs(y - from_y);
        break;
      case FocusDirection::Right:
        primary = x - from_x;
        secondary = std::abs(y - from_y);
        break;
    }
    // Negated so a NaN primary is ignored rather than treated as a candidate.
    if (!(primary > 0.0)) {
      if (primary == 0.0) {
        const double distance = std::abs(secondary);
        if (!std::isnan(distance) &&
            (boundary_best == index_ || distance < boundary_distance)) {
          boundary_best = i;
          boundary_distance = distance;
        }
      }
      continue;
    }

    const double score = primary + 2.0 * secondary;
    if (std::isnan(score)) continue;
    if (strict_best == index_ || score < strict_score) {
      strict_best = i;
      strict_score = score;
    }
  }

  return strict_best != index_ ? strict_best : boundary_best;
}

std::string_view FocusRing::move(FocusDirection direction) {
  index_ = target_index(direction);
  return focused_id();
}

PadEvent FocusRing::step(const PadState& state) {
  PadEvent event;

  const bool fresh_up = state.up && !previous_pad_.up;
  const bool fresh_down = state.down && !previous_pad_.down;
  const bool fresh_left = state.left && !previous_pad_.left;
  const bool fresh_right = state.right && !previous_pad_.right;

  if (fresh_up || fresh_down || fresh_left || fresh_right) {
    const std::size_t before = index_;
    if (fresh_up)
      index_ = target_index(FocusDirection::Up);
    else if (fresh_down)
      index_ = target_index(FocusDirection::Down);
    else if (fresh_left)
      index_ = target_index(FocusDirection::Left);
    else
      index_ = target_index(FocusDirection::Right);
    event.changed = index_ != before;
  }

  if (state.confirm && !previous_pad_.confirm) event.activated_id = std::string(focused_id());

  previous_pad_ = state;
  event.focused_id = std::string(focused_id());
  return event;
}

bool FocusRing::full_traversal() const {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    for (std::size_t j = i + 1; j < entries_.size(); ++j) {
      if (entries_[i].id == entries_[j].id) return false;
    }
  }
  if (entries_.empty()) return true;

  std::size_t cursor = 0;
  bool walked = true;
  for (std::size_t visited = 0; visited < entries_.size(); ++visited) {
    if (entries_[cursor].id != entries_[visited].id) {
      walked = false;
      break;
    }
    cursor = (cursor + 1) % entries_.size();
  }
  if (cursor != 0) walked = false;
  return walked;
}

}  // namespace poko::studio
