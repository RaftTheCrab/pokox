#include "poko/studio/ui_hot_reload.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace poko::studio {
namespace {

using StateList = std::vector<StateEntry>;

StateList::iterator find_state(StateList& entries, std::string_view name) {
  return std::lower_bound(entries.begin(), entries.end(), name,
                          [](const StateEntry& entry, std::string_view key) {
                            return std::string_view{entry.name} < key;
                          });
}

StateList::const_iterator find_state(const StateList& entries, std::string_view name) {
  return std::lower_bound(entries.begin(), entries.end(), name,
                          [](const StateEntry& entry, std::string_view key) {
                            return std::string_view{entry.name} < key;
                          });
}

void declare_state(StateList& entries, const StateEntry& entry) {
  const auto it = find_state(entries, entry.name);
  if (it != entries.end() && it->name == entry.name) {
    *it = entry;
    return;
  }
  entries.insert(it, entry);
}

}  // namespace

HotReloadResult HotReloadSession::apply(const Node& root, LayoutRect viewport) {
  const LayoutResult layout = solve_layout(root, viewport);
  if (!layout.ok()) {
    return HotReloadResult{false, revision_, layout.error};
  }
  Node next_root = root;
  root_ = std::move(next_root);
  ++revision_;
  return HotReloadResult{true, revision_, std::nullopt};
}

HotReloadResult HotReloadSession::apply(const HotReloadPatch& patch,
                                        LayoutRect viewport) {
  const LayoutResult layout = solve_layout(patch.root, viewport);
  if (!layout.ok()) {
    return HotReloadResult{false, revision_, layout.error};
  }

  Node next_root = patch.root;
  StateList next_state = state_;
  for (const StateEntry& entry : patch.state) {
    declare_state(next_state, entry);
  }

  root_ = std::move(next_root);
  state_ = std::move(next_state);
  ++revision_;
  return HotReloadResult{true, revision_, std::nullopt};
}

std::string_view HotReloadSession::state_value(std::string_view name) const {
  const auto it = find_state(state_, name);
  if (it == state_.end() || it->name != name) {
    return {};
  }
  return it->value;
}

}  // namespace poko::studio
