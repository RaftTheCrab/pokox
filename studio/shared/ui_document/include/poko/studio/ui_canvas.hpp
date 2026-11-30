#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-03: the maker canvas. It is the headless model behind the canvas panel:
// the design-frame view transform, rulers, grid and guide snapping, selection
// (click, additive toggle, marquee) and the 9-slice editor geometry/handles.
// Rendering and input wiring stay in the editor shell; everything here is
// deterministic and unit-testable.

struct CanvasPoint {
  double x = 0.0;
  double y = 0.0;
};

struct CanvasView {
  double zoom = 1.0;   // screen pixels per design dp
  CanvasPoint pan{};   // screen position of design (0, 0)
  double viewport_w = 0.0;
  double viewport_h = 0.0;
};

enum class CanvasAxis : std::uint8_t {
  Horizontal = 0,  // a horizontal ruler (measures x); a horizontal guide
  Vertical = 1,    // a vertical ruler (measures y); a vertical guide pins x
};

// A guide is one fixed design-space line. `position` is x for Vertical guides
// and y for Horizontal ones.
struct Guide {
  CanvasAxis axis = CanvasAxis::Vertical;
  double position = 0.0;
};

struct RulerTick {
  double design = 0.0;
  double screen = 0.0;
  bool major = false;
};

enum class NineSliceHandle : std::uint8_t { None = 0, Left, Top, Right, Bottom };

struct NineSliceRegions {
  // Row-major: 0 top-left, 1 top, 2 top-right, 3 left, 4 center, ... 8
  // bottom-right.
  LayoutRect cells[9]{};
};

[[nodiscard]] CanvasPoint canvas_to_design(const CanvasView& view, CanvasPoint screen);
[[nodiscard]] CanvasPoint canvas_to_screen(const CanvasView& view, CanvasPoint design);

[[nodiscard]] NineSliceRegions nine_slice_regions(const LayoutRect& box,
                                                  const NineSlice& slice);

class UiCanvas {
 public:
  static constexpr double kMinZoom = 0.1;
  static constexpr double kMaxZoom = 8.0;
  static constexpr double kDefaultSnapScreen = 6.0;

  UiCanvas();

  void set_design_frame(const LayoutRect& frame);
  [[nodiscard]] const LayoutRect& design_frame() const noexcept { return design_frame_; }

  void set_viewport(double width, double height);
  void set_view(double zoom, CanvasPoint pan);
  void zoom_around(double zoom, CanvasPoint screen_anchor);
  [[nodiscard]] const CanvasView& view() const noexcept { return view_; }

  [[nodiscard]] CanvasPoint to_design(CanvasPoint screen) const;
  [[nodiscard]] CanvasPoint to_screen(CanvasPoint design) const;

  // Topmost node under the screen point; empty when nothing (or only the
  // root, unless include_root) is hit. Later entries paint over earlier ones.
  [[nodiscard]] std::string hit_test(const LayoutResult& layout, CanvasPoint screen,
                                     bool include_root = false) const;

  void select_at(const LayoutResult& layout, CanvasPoint screen, bool additive = false);
  void select_marquee(const LayoutResult& layout, CanvasPoint a_screen,
                      CanvasPoint b_screen, bool additive = false);
  void clear_selection();
  [[nodiscard]] bool is_selected(std::string_view id) const;
  [[nodiscard]] const std::vector<std::string>& selection() const noexcept {
    return selection_;
  }

  void set_grid(double design_step);
  [[nodiscard]] double grid() const noexcept { return grid_; }

  [[nodiscard]] std::vector<RulerTick> ruler_ticks(CanvasAxis axis) const;

  std::size_t add_guide(CanvasAxis axis, double position);
  bool move_guide(std::size_t index, double position);
  bool remove_guide(std::size_t index);
  [[nodiscard]] const std::vector<Guide>& guides() const noexcept { return guides_; }

  struct SnapResult {
    CanvasPoint position{};
    bool x_snapped = false;
    bool y_snapped = false;
  };

  // Snaps a dragged node's left/center/right (or top/middle/bottom) to the
  // nearest guide or grid line within `threshold_screen` pixels. Guides win
  // ties against the grid.
  [[nodiscard]] SnapResult snap_position(const LayoutResult& layout,
                                         std::string_view id, CanvasPoint desired,
                                         double threshold_screen = kDefaultSnapScreen) const;

 private:
  CanvasView view_;
  LayoutRect design_frame_{0.0, 0.0, 1080.0, 1920.0};
  std::vector<std::string> selection_;
  std::vector<Guide> guides_;
  double grid_ = 8.0;
};

// 9-slice editor geometry: handle hit-testing in screen space and dragging a
// handle back to a new inset (clamped so opposite insets never cross).
[[nodiscard]] NineSliceHandle nine_slice_handle_at(const LayoutRect& box,
                                                   const NineSlice& slice,
                                                   const CanvasView& view,
                                                   CanvasPoint screen,
                                                   double tolerance_screen = 6.0);
[[nodiscard]] NineSlice nine_slice_drag(const LayoutRect& box, NineSlice slice,
                                        NineSliceHandle handle, const CanvasView& view,
                                        CanvasPoint screen);

}  // namespace poko::studio
