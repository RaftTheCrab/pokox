#include "poko/studio/ui_canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace poko::studio {
namespace {

double clamp_zoom(double zoom) {
  return std::clamp(zoom, UiCanvas::kMinZoom, UiCanvas::kMaxZoom);
}

double nice_major_step(double zoom) {
  static constexpr double kSteps[] = {1.0,    2.0,    5.0,    10.0,   20.0,   25.0,
                                      50.0,   100.0,  200.0,  250.0,  500.0,  1000.0,
                                      2000.0, 2500.0, 5000.0, 10000.0, 20000.0, 50000.0,
                                      100000.0};
  for (const double step : kSteps)
    if (step * zoom >= 64.0) return step;
  return kSteps[sizeof(kSteps) / sizeof(kSteps[0]) - 1];
}

struct Insets {
  double left = 0.0;
  double top = 0.0;
  double right = 0.0;
  double bottom = 0.0;
};

Insets clamped_insets(const LayoutRect& box, const NineSlice& slice) {
  const double w = std::max(0.0, box.w);
  const double h = std::max(0.0, box.h);
  Insets insets;
  insets.left = std::clamp(static_cast<double>(slice.left), 0.0, w);
  insets.right = std::clamp(static_cast<double>(slice.right), 0.0, w - insets.left);
  insets.top = std::clamp(static_cast<double>(slice.top), 0.0, h);
  insets.bottom = std::clamp(static_cast<double>(slice.bottom), 0.0, h - insets.top);
  return insets;
}

bool rect_contains(const LayoutRect& rect, CanvasPoint point) {
  return point.x >= rect.x && point.x <= rect.x + rect.w && point.y >= rect.y &&
         point.y <= rect.y + rect.h;
}

bool rect_intersects(const LayoutRect& a, const LayoutRect& b) {
  return a.x <= b.x + b.w && b.x <= a.x + a.w && a.y <= b.y + b.h && b.y <= a.y + a.h;
}

struct AxisSnap {
  double delta = 0.0;
  bool found = false;
  bool from_guide = false;
};

AxisSnap best_axis_snap(const std::vector<Guide>& guides, CanvasAxis axis, double grid,
                        const double edges[3], double threshold) {
  AxisSnap best;
  const auto consider = [&](double delta, bool guide) {
    if (std::fabs(delta) > threshold) return;
    const double magnitude = std::fabs(delta);
    if (!best.found || magnitude < std::fabs(best.delta) - 1e-9 ||
        (magnitude <= std::fabs(best.delta) + 1e-9 && guide && !best.from_guide)) {
      best.delta = delta;
      best.found = true;
      best.from_guide = guide;
    }
  };
  for (const Guide& guide : guides)
    if (guide.axis == axis)
      for (int i = 0; i < 3; ++i) consider(guide.position - edges[i], true);
  if (grid > 0.0)
    for (int i = 0; i < 3; ++i) consider(std::round(edges[i] / grid) * grid - edges[i], false);
  return best;
}

}  // namespace

CanvasPoint canvas_to_design(const CanvasView& view, CanvasPoint screen) {
  if (view.zoom <= 0.0) return CanvasPoint{};
  return CanvasPoint{(screen.x - view.pan.x) / view.zoom,
                     (screen.y - view.pan.y) / view.zoom};
}

CanvasPoint canvas_to_screen(const CanvasView& view, CanvasPoint design) {
  return CanvasPoint{view.pan.x + design.x * view.zoom,
                     view.pan.y + design.y * view.zoom};
}

NineSliceRegions nine_slice_regions(const LayoutRect& box, const NineSlice& slice) {
  const Insets insets = clamped_insets(box, slice);
  const double xs[4] = {box.x, box.x + insets.left, box.x + box.w - insets.right,
                        box.x + box.w};
  const double ys[4] = {box.y, box.y + insets.top, box.y + box.h - insets.bottom,
                        box.y + box.h};
  NineSliceRegions regions;
  int cell = 0;
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col)
      regions.cells[cell++] =
          LayoutRect{xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]};
  return regions;
}

UiCanvas::UiCanvas() = default;

void UiCanvas::set_design_frame(const LayoutRect& frame) { design_frame_ = frame; }

void UiCanvas::set_viewport(double width, double height) {
  view_.viewport_w = std::max(0.0, width);
  view_.viewport_h = std::max(0.0, height);
}

void UiCanvas::set_view(double zoom, CanvasPoint pan) {
  view_.zoom = clamp_zoom(zoom);
  view_.pan = pan;
}

void UiCanvas::zoom_around(double zoom, CanvasPoint screen_anchor) {
  const double next = clamp_zoom(zoom);
  const double factor = next / view_.zoom;
  view_.pan.x = screen_anchor.x - (screen_anchor.x - view_.pan.x) * factor;
  view_.pan.y = screen_anchor.y - (screen_anchor.y - view_.pan.y) * factor;
  view_.zoom = next;
}

CanvasPoint UiCanvas::to_design(CanvasPoint screen) const {
  return canvas_to_design(view_, screen);
}

CanvasPoint UiCanvas::to_screen(CanvasPoint design) const {
  return canvas_to_screen(view_, design);
}

std::string UiCanvas::hit_test(const LayoutResult& layout, CanvasPoint screen,
                               bool include_root) const {
  const CanvasPoint point = to_design(screen);
  for (std::size_t i = layout.nodes.size(); i-- > 0;) {
    if (!include_root && i == 0) continue;
    const LayoutEntry& entry = layout.nodes[i];
    if (entry.node && rect_contains(entry.bounds, point)) return entry.node->id;
  }
  return {};
}

void UiCanvas::select_at(const LayoutResult& layout, CanvasPoint screen, bool additive) {
  const std::string hit = hit_test(layout, screen);
  if (hit.empty()) {
    if (!additive) selection_.clear();
    return;
  }
  if (!additive) {
    selection_.assign(1, hit);
    return;
  }
  const auto it = std::find(selection_.begin(), selection_.end(), hit);
  if (it != selection_.end())
    selection_.erase(it);
  else
    selection_.push_back(hit);
}

void UiCanvas::select_marquee(const LayoutResult& layout, CanvasPoint a_screen,
                              CanvasPoint b_screen, bool additive) {
  const CanvasPoint a = to_design(a_screen);
  const CanvasPoint b = to_design(b_screen);
  const LayoutRect box{std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x),
                       std::fabs(b.y - a.y)};
  std::vector<std::string> selected;
  if (additive) selected = selection_;
  for (std::size_t i = 1; i < layout.nodes.size(); ++i) {
    const LayoutEntry& entry = layout.nodes[i];
    if (!entry.node || !rect_intersects(entry.bounds, box)) continue;
    if (std::find(selected.begin(), selected.end(), entry.node->id) == selected.end())
      selected.push_back(entry.node->id);
  }
  selection_ = std::move(selected);
}

void UiCanvas::clear_selection() { selection_.clear(); }

bool UiCanvas::is_selected(std::string_view id) const {
  return std::find(selection_.begin(), selection_.end(), id) != selection_.end();
}

void UiCanvas::set_grid(double design_step) { grid_ = design_step > 0.0 ? design_step : 0.0; }

std::vector<RulerTick> UiCanvas::ruler_ticks(CanvasAxis axis) const {
  std::vector<RulerTick> ticks;
  const double extent =
      axis == CanvasAxis::Horizontal ? view_.viewport_w : view_.viewport_h;
  const double origin = axis == CanvasAxis::Horizontal ? view_.pan.x : view_.pan.y;
  if (view_.zoom <= 0.0 || extent <= 0.0) return ticks;

  const double major = nice_major_step(view_.zoom);
  double minor = major / 5.0;
  if (minor * view_.zoom < 5.0) minor = major;
  const double first_design = -origin / view_.zoom;
  const double last_design = (extent - origin) / view_.zoom;
  const double start = std::ceil(first_design / minor - 1e-9) * minor;
  for (double design = start; design <= last_design + 1e-9; design += minor) {
    const bool is_major = std::fabs(std::remainder(design, major)) < 1e-9;
    ticks.push_back(RulerTick{design, origin + design * view_.zoom, is_major});
    if (ticks.size() >= 4096) break;
  }
  return ticks;
}

std::size_t UiCanvas::add_guide(CanvasAxis axis, double position) {
  guides_.push_back(Guide{axis, position});
  return guides_.size() - 1;
}

bool UiCanvas::move_guide(std::size_t index, double position) {
  if (index >= guides_.size()) return false;
  guides_[index].position = position;
  return true;
}

bool UiCanvas::remove_guide(std::size_t index) {
  if (index >= guides_.size()) return false;
  guides_.erase(guides_.begin() + static_cast<std::ptrdiff_t>(index));
  return true;
}

UiCanvas::SnapResult UiCanvas::snap_position(const LayoutResult& layout,
                                             std::string_view id, CanvasPoint desired,
                                             double threshold_screen) const {
  SnapResult result{desired, false, false};
  const LayoutRect* bounds = layout.bounds_of(id);
  if (!bounds) return result;

  const double threshold = threshold_screen / view_.zoom;
  const double xs[3] = {desired.x, desired.x + bounds->w / 2.0, desired.x + bounds->w};
  const double ys[3] = {desired.y, desired.y + bounds->h / 2.0, desired.y + bounds->h};

  const AxisSnap x = best_axis_snap(guides_, CanvasAxis::Vertical, grid_, xs, threshold);
  if (x.found) {
    result.position.x += x.delta;
    result.x_snapped = true;
  }
  const AxisSnap y = best_axis_snap(guides_, CanvasAxis::Horizontal, grid_, ys, threshold);
  if (y.found) {
    result.position.y += y.delta;
    result.y_snapped = true;
  }
  return result;
}

NineSliceHandle nine_slice_handle_at(const LayoutRect& box, const NineSlice& slice,
                                     const CanvasView& view, CanvasPoint screen,
                                     double tolerance_screen) {
  if (view.zoom <= 0.0) return NineSliceHandle::None;
  const Insets insets = clamped_insets(box, slice);
  const auto sx = [&](double design_x) { return view.pan.x + design_x * view.zoom; };
  const auto sy = [&](double design_y) { return view.pan.y + design_y * view.zoom; };
  const double x0 = sx(box.x);
  const double x1 = sx(box.x + insets.left);
  const double x2 = sx(box.x + box.w - insets.right);
  const double x3 = sx(box.x + box.w);
  const double y0 = sy(box.y);
  const double y1 = sy(box.y + insets.top);
  const double y2 = sy(box.y + box.h - insets.bottom);
  const double y3 = sy(box.y + box.h);
  const auto within = [&](double value, double low, double high) {
    return value >= low - tolerance_screen && value <= high + tolerance_screen;
  };
  if (std::fabs(screen.x - x1) <= tolerance_screen && within(screen.y, y0, y3))
    return NineSliceHandle::Left;
  if (std::fabs(screen.x - x2) <= tolerance_screen && within(screen.y, y0, y3))
    return NineSliceHandle::Right;
  if (std::fabs(screen.y - y1) <= tolerance_screen && within(screen.x, x0, x3))
    return NineSliceHandle::Top;
  if (std::fabs(screen.y - y2) <= tolerance_screen && within(screen.x, x0, x3))
    return NineSliceHandle::Bottom;
  return NineSliceHandle::None;
}

NineSlice nine_slice_drag(const LayoutRect& box, NineSlice slice, NineSliceHandle handle,
                          const CanvasView& view, CanvasPoint screen) {
  const CanvasPoint design = canvas_to_design(view, screen);
  const int w = static_cast<int>(std::floor(std::max(0.0, box.w)));
  const int h = static_cast<int>(std::floor(std::max(0.0, box.h)));
  const auto to_inset = [](double value) { return static_cast<int>(std::lround(value)); };
  switch (handle) {
    case NineSliceHandle::Left:
      slice.left = std::clamp(to_inset(design.x - box.x), 0, std::max(0, w - slice.right));
      break;
    case NineSliceHandle::Right:
      slice.right =
          std::clamp(to_inset(box.x + box.w - design.x), 0, std::max(0, w - slice.left));
      break;
    case NineSliceHandle::Top:
      slice.top = std::clamp(to_inset(design.y - box.y), 0, std::max(0, h - slice.bottom));
      break;
    case NineSliceHandle::Bottom:
      slice.bottom =
          std::clamp(to_inset(box.y + box.h - design.y), 0, std::max(0, h - slice.top));
      break;
    case NineSliceHandle::None:
      break;
  }
  return slice;
}

}  // namespace poko::studio
