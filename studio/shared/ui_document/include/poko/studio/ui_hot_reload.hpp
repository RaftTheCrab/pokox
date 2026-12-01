#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-08: hot reload patches. The maker saves a new document revision while a
// preview is live; the session validates the revision by solving its layout at
// the preview viewport, then commits the root and the declared `@state` values
// together. A rejected revision leaves the previous root, state and revision
// intact, so nothing is ever half-applied. State the patch does not declare
// keeps its live value: saving never resets what the player already typed.
//
// `state()` is ordered by name, independent of the order patches declare
// entries in. A name declared twice in one patch takes the last value.

struct StateEntry {
  std::string name;
  std::string value;

  [[nodiscard]] bool operator==(const StateEntry&) const = default;
};

// A full document revision plus the `@state` entries the maker declares.
struct HotReloadPatch {
  Node root;
  std::vector<StateEntry> state;

  [[nodiscard]] bool operator==(const HotReloadPatch&) const = default;
};

struct HotReloadResult {
  bool applied = false;
  std::uint32_t revision = 0;  // live revision after the call
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return applied; }
};

class HotReloadSession {
 public:
  // 360x800 dp: the portrait phone the maker previews by default.
  static constexpr LayoutRect kDefaultViewport{0.0, 0.0, 360.0, 800.0};

  HotReloadSession() = default;

  // Solves the new root at `viewport` before committing. On a layout error
  // nothing changes and the result carries the solver's error.
  [[nodiscard]] HotReloadResult apply(const Node& root,
                                      LayoutRect viewport = kDefaultViewport);
  [[nodiscard]] HotReloadResult apply(const HotReloadPatch& patch,
                                      LayoutRect viewport = kDefaultViewport);

  [[nodiscard]] const Node& root() const { return root_; }
  [[nodiscard]] const std::vector<StateEntry>& state() const { return state_; }
  // Empty view when `name` is absent. The view points into the session and
  // stays valid until the next apply().
  [[nodiscard]] std::string_view state_value(std::string_view name) const;
  [[nodiscard]] std::uint32_t revision() const { return revision_; }

 private:
  Node root_;
  std::vector<StateEntry> state_;  // sorted by name
  std::uint32_t revision_ = 0;
};

}  // namespace poko::studio
