// STU-03: the maker canvas model. Asserts the view transform, ruler ticks,
// grid/guide snapping, click/ marquee selection and the 9-slice editor
// geometry, all headless.
#include "poko/studio/ui_canvas.hpp"

#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

#define CHECK_NEAR(a, b)                                                          \
  do {                                                                            \
    const double actual_ = (a);                                                   \
    const double expected_ = (b);                                                 \
    if (std::fabs(actual_ - expected_) > 1e-9) {                                  \
      std::fprintf(stderr, "FAIL line %d: %s == %.6f, expected %.6f\n", __LINE__, \
                   #a, actual_, expected_);                                       \
      ++failures;                                                                 \
    }                                                                             \
  } while (0)

using namespace poko::studio;
using SnapResult = UiCanvas::SnapResult;

// A flat pre-order layout: entry 0 is the root, later entries paint over it.
struct Scene {
  std::deque<Node> nodes;
  LayoutResult layout;

  void add(std::string id, LayoutRect bounds) {
    nodes.emplace_back();
    nodes.back().id = std::move(id);
    layout.nodes.push_back(LayoutEntry{&nodes.back(), bounds});
  }
};

Scene make_scene() {
  Scene scene;
  scene.add("root", LayoutRect{0.0, 0.0, 1000.0, 1000.0});
  scene.add("a", LayoutRect{0.0, 0.0, 100.0, 100.0});
  scene.add("b", LayoutRect{50.0, 50.0, 100.0, 100.0});
  scene.add("c", LayoutRect{400.0, 400.0, 100.0, 100.0});
  return scene;
}

void test_view_transform() {
  UiCanvas canvas;
  canvas.set_view(2.0, CanvasPoint{30.0, 40.0});
  const CanvasPoint design = canvas.to_design(CanvasPoint{130.0, 140.0});
  CHECK_NEAR(design.x, 50.0);
  CHECK_NEAR(design.y, 50.0);
  const CanvasPoint screen = canvas.to_screen(CanvasPoint{50.0, 50.0});
  CHECK_NEAR(screen.x, 130.0);
  CHECK_NEAR(screen.y, 140.0);

  // Zoom is clamped to the documented range.
  canvas.set_view(0.001, CanvasPoint{});
  CHECK_NEAR(canvas.view().zoom, UiCanvas::kMinZoom);
  canvas.set_view(1000.0, CanvasPoint{});
  CHECK_NEAR(canvas.view().zoom, UiCanvas::kMaxZoom);

  // Zooming around a screen anchor keeps the design point under it fixed.
  canvas.set_view(1.0, CanvasPoint{0.0, 0.0});
  canvas.zoom_around(2.0, CanvasPoint{100.0, 50.0});
  CHECK_NEAR(canvas.view().zoom, 2.0);
  const CanvasPoint anchored = canvas.to_design(CanvasPoint{100.0, 50.0});
  CHECK_NEAR(anchored.x, 100.0);
  CHECK_NEAR(anchored.y, 50.0);
}

void test_hit_test() {
  Scene scene = make_scene();
  UiCanvas canvas;

  CHECK(canvas.hit_test(scene.layout, CanvasPoint{10.0, 10.0}) == "a");
  // Later siblings paint over earlier ones.
  CHECK(canvas.hit_test(scene.layout, CanvasPoint{60.0, 60.0}) == "b");
  CHECK(canvas.hit_test(scene.layout, CanvasPoint{450.0, 450.0}) == "c");
  // The root is not selectable unless asked for.
  CHECK(canvas.hit_test(scene.layout, CanvasPoint{900.0, 900.0}).empty());
  CHECK(canvas.hit_test(scene.layout, CanvasPoint{900.0, 900.0}, true) == "root");

  // Hit-testing goes through the view transform.
  canvas.set_view(2.0, CanvasPoint{100.0, 100.0});
  CHECK(canvas.hit_test(scene.layout, CanvasPoint{120.0, 120.0}) == "a");
}

void test_selection() {
  Scene scene = make_scene();
  UiCanvas canvas;

  canvas.select_at(scene.layout, CanvasPoint{60.0, 60.0});
  CHECK(canvas.selection().size() == 1);
  CHECK(canvas.is_selected("b"));

  // Additive click appends when not selected and toggles off when selected.
  canvas.select_at(scene.layout, CanvasPoint{10.0, 10.0}, true);
  CHECK(canvas.selection().size() == 2);
  CHECK(canvas.is_selected("a"));
  canvas.select_at(scene.layout, CanvasPoint{60.0, 60.0}, true);
  CHECK(canvas.selection().size() == 1);
  CHECK(canvas.is_selected("a"));

  // A plain click on empty canvas clears.
  canvas.select_at(scene.layout, CanvasPoint{900.0, 900.0});
  CHECK(canvas.selection().empty());

  // Marquee selects every intersecting node in document order, never the root.
  canvas.select_marquee(scene.layout, CanvasPoint{0.0, 0.0}, CanvasPoint{120.0, 120.0});
  CHECK(canvas.selection().size() == 2);
  CHECK(canvas.selection()[0] == "a");
  CHECK(canvas.selection()[1] == "b");

  // Additive marquee keeps the previous selection first.
  canvas.select_at(scene.layout, CanvasPoint{450.0, 450.0});
  canvas.select_marquee(scene.layout, CanvasPoint{0.0, 0.0}, CanvasPoint{120.0, 120.0}, true);
  CHECK(canvas.selection().size() == 3);
  CHECK(canvas.selection()[0] == "c");
  CHECK(canvas.selection()[1] == "a");
  CHECK(canvas.selection()[2] == "b");

  canvas.clear_selection();
  CHECK(canvas.selection().empty());
}

void test_rulers() {
  UiCanvas canvas;
  canvas.set_viewport(800.0, 600.0);
  canvas.set_view(1.0, CanvasPoint{0.0, 0.0});

  const std::vector<RulerTick> x = canvas.ruler_ticks(CanvasAxis::Horizontal);
  CHECK(!x.empty());
  CHECK_NEAR(x[0].design, 0.0);
  CHECK_NEAR(x[0].screen, 0.0);
  CHECK(x[0].major);
  CHECK_NEAR(x[1].design, 20.0);
  CHECK(!x[1].major);
  // Major step is 100 design units at zoom 1; minor ticks every 20.
  CHECK_NEAR(x[5].design, 100.0);
  CHECK_NEAR(x[5].screen, 100.0);
  CHECK(x[5].major);

  // Panning and zooming: major step 50, design 0 sits at screen 37.
  canvas.set_view(2.0, CanvasPoint{37.0, 0.0});
  const std::vector<RulerTick> panned = canvas.ruler_ticks(CanvasAxis::Horizontal);
  bool found_zero = false;
  for (const RulerTick& tick : panned) {
    if (std::fabs(tick.design) < 1e-9) {
      found_zero = true;
      CHECK_NEAR(tick.screen, 37.0);
      CHECK(tick.major);
    }
  }
  CHECK(found_zero);
  for (const RulerTick& tick : panned) CHECK(std::fabs(tick.screen - (37.0 + tick.design * 2.0)) < 1e-9);

  // The vertical ruler measures y.
  const std::vector<RulerTick> y = canvas.ruler_ticks(CanvasAxis::Vertical);
  CHECK(!y.empty());
  CHECK(y.back().screen <= 600.0 + 1e-9);
}

void test_guides() {
  UiCanvas canvas;
  const std::size_t v = canvas.add_guide(CanvasAxis::Vertical, 100.0);
  const std::size_t h = canvas.add_guide(CanvasAxis::Horizontal, 50.0);
  CHECK(canvas.guides().size() == 2);
  CHECK(v == 0 && h == 1);
  CHECK(canvas.guides()[0].axis == CanvasAxis::Vertical);
  CHECK_NEAR(canvas.guides()[0].position, 100.0);

  CHECK(canvas.move_guide(0, 120.0));
  CHECK_NEAR(canvas.guides()[0].position, 120.0);
  CHECK(!canvas.move_guide(9, 0.0));

  CHECK(canvas.remove_guide(1));
  CHECK(canvas.guides().size() == 1);
  CHECK(!canvas.remove_guide(5));
}

UiCanvas::SnapResult snap_with_guides(UiCanvas& canvas, const Scene& scene) {
  return canvas.snap_position(scene.layout, "a", CanvasPoint{97.0, 203.0});
}

void test_snapping() {
  Scene scene = make_scene();
  UiCanvas canvas;
  canvas.set_view(1.0, CanvasPoint{0.0, 0.0});
  canvas.set_grid(0.0);  // guides only
  canvas.add_guide(CanvasAxis::Vertical, 100.0);

  // Left edge 3 px from the guide snaps to it; the free axis stays put.
  SnapResult snapped = snap_with_guides(canvas, scene);
  CHECK(snapped.x_snapped);
  CHECK(!snapped.y_snapped);
  CHECK_NEAR(snapped.position.x, 100.0);
  CHECK_NEAR(snapped.position.y, 203.0);

  // Guides beat the grid on an equal-magnitude tie: desired 98 is 2 away from
  // guide 100 and 2 away from grid line 96.
  canvas.set_grid(8.0);
  const SnapResult tie = canvas.snap_position(scene.layout, "a", CanvasPoint{98.0, 203.0});
  CHECK(tie.x_snapped);
  CHECK_NEAR(tie.position.x, 100.0);

  // Without guides, the nearest edge snaps to the grid: node centre 143 is
  // 1 away from grid line 144. The right edge ties at the same distance; the
  // first edge considered (left, centre, right) wins.
  UiCanvas grid_only;
  grid_only.set_view(1.0, CanvasPoint{0.0, 0.0});
  grid_only.set_grid(8.0);
  const SnapResult grid = grid_only.snap_position(scene.layout, "a", CanvasPoint{93.0, 203.0});
  CHECK(grid.x_snapped);
  CHECK_NEAR(grid.position.x, 94.0);

  // Unknown ids are returned untouched.
  const SnapResult unknown =
      grid_only.snap_position(scene.layout, "nope", CanvasPoint{1.5, 2.5});
  CHECK(!unknown.x_snapped && !unknown.y_snapped);
  CHECK_NEAR(unknown.position.x, 1.5);
  CHECK_NEAR(unknown.position.y, 2.5);
}

void test_nine_slice_regions() {
  const LayoutRect box{0.0, 0.0, 100.0, 100.0};
  NineSlice slice;
  slice.left = 10;
  slice.right = 10;
  slice.top = 5;
  slice.bottom = 5;

  const NineSliceRegions regions = nine_slice_regions(box, slice);
  CHECK_NEAR(regions.cells[0].x, 0.0);
  CHECK_NEAR(regions.cells[0].y, 0.0);
  CHECK_NEAR(regions.cells[0].w, 10.0);
  CHECK_NEAR(regions.cells[0].h, 5.0);

  CHECK_NEAR(regions.cells[4].x, 10.0);
  CHECK_NEAR(regions.cells[4].y, 5.0);
  CHECK_NEAR(regions.cells[4].w, 80.0);
  CHECK_NEAR(regions.cells[4].h, 90.0);

  CHECK_NEAR(regions.cells[8].x, 90.0);
  CHECK_NEAR(regions.cells[8].y, 95.0);
  CHECK_NEAR(regions.cells[8].w, 10.0);
  CHECK_NEAR(regions.cells[8].h, 5.0);

  // Insets clamp so the pillars never cross: left wins, right keeps the rest.
  NineSlice tight;
  tight.left = 15;
  tight.right = 15;
  const NineSliceRegions clamped = nine_slice_regions(LayoutRect{0.0, 0.0, 20.0, 20.0}, tight);
  CHECK_NEAR(clamped.cells[3].w, 15.0);
  CHECK_NEAR(clamped.cells[4].w, 0.0);
  CHECK_NEAR(clamped.cells[5].w, 5.0);
}

void test_nine_slice_handles() {
  const LayoutRect box{0.0, 0.0, 100.0, 100.0};
  NineSlice slice;
  slice.left = 10;
  slice.top = 5;
  slice.right = 10;
  slice.bottom = 5;

  CanvasView view;
  view.zoom = 1.0;
  view.pan = CanvasPoint{0.0, 0.0};

  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{10.0, 50.0}) ==
        NineSliceHandle::Left);
  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{50.0, 5.0}) ==
        NineSliceHandle::Top);
  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{90.0, 50.0}) ==
        NineSliceHandle::Right);
  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{50.0, 95.0}) ==
        NineSliceHandle::Bottom);
  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{50.0, 50.0}) ==
        NineSliceHandle::None);

  NineSlice dragged = nine_slice_drag(box, slice, NineSliceHandle::Left, view,
                                      CanvasPoint{30.0, 50.0});
  CHECK(dragged.left == 30);
  dragged = nine_slice_drag(box, slice, NineSliceHandle::Left, view, CanvasPoint{500.0, 50.0});
  CHECK(dragged.left == 90);  // clamped at w - right

  // Handles live in screen space: at zoom 2 with pan 50 the left line is at 70.
  view.zoom = 2.0;
  view.pan = CanvasPoint{50.0, 0.0};
  CHECK(nine_slice_handle_at(box, slice, view, CanvasPoint{70.0, 100.0}) ==
        NineSliceHandle::Left);
  dragged = nine_slice_drag(box, slice, NineSliceHandle::Left, view, CanvasPoint{110.0, 100.0});
  CHECK(dragged.left == 30);
}

}  // namespace

int main() {
  test_view_transform();
  test_hit_test();
  test_selection();
  test_rulers();
  test_guides();
  test_snapping();
  test_nine_slice_regions();
  test_nine_slice_handles();
  if (failures == 0) std::printf("ui_canvas_test: all checks passed\n");
  return failures == 0 ? 0 : 1;
}
