// LOC-04: right-to-left layout mode. Asserts locale detection, the anchor
// mapping, that mirroring reflects solved boxes (x' = viewport.width - (x + w))
// without clipping, that ids, pre-order, sizes and text survive the reflection,
// that Ltr returns the preview untouched, and that errored frames stay errors.
#include "poko/studio/ui_rtl.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using namespace poko::studio;

bool near(double a, double b) { return std::fabs(a - b) <= 1e-9; }

// PreviewNode's defaulted equality is deleted because LayoutRect has none.
bool same_node(const PreviewNode& a, const PreviewNode& b) {
  return a.id == b.id && a.type == b.type && near(a.bounds.x, b.bounds.x) &&
         near(a.bounds.y, b.bounds.y) && near(a.bounds.w, b.bounds.w) &&
         near(a.bounds.h, b.bounds.h) && a.text == b.text && a.visible == b.visible;
}

bool same_nodes(const std::vector<PreviewNode>& a, const std::vector<PreviewNode>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (!same_node(a[i], b[i])) return false;
  return true;
}

Node node_with(const char* id, NodeType type) {
  Node node;
  node.id = id;
  node.type = type;
  return node;
}

Size fixed(std::int32_t px) {
  Size size;
  size.kind = SizeKind::Fixed;
  size.px = px;
  return size;
}

// Root 1280x720: a left sidebar with two children, a top-left title and button,
// a horizontally centered banner, and a bottom-right status label.
Node demo_document() {
  Node root = node_with("root", NodeType::Panel);

  Node sidebar = node_with("sidebar", NodeType::Panel);
  sidebar.layout.anchor = Anchor::Left;
  sidebar.layout.width = fixed(240);
  sidebar.layout.height.kind = SizeKind::Fill;

  Node nav_label = node_with("navLabel", NodeType::Label);
  nav_label.layout.anchor = Anchor::TopLeft;
  nav_label.layout.offset.x = fixed(8);
  nav_label.layout.offset.y = fixed(8);
  nav_label.layout.width = fixed(200);
  nav_label.layout.height = fixed(24);
  nav_label.text = "Menu";

  Node nav_bottom = node_with("navBottom", NodeType::Label);
  nav_bottom.layout.anchor = Anchor::BottomLeft;
  nav_bottom.layout.offset.x = fixed(8);
  nav_bottom.layout.offset.y = fixed(8);
  nav_bottom.layout.width = fixed(200);
  nav_bottom.layout.height = fixed(32);
  nav_bottom.text = "Version";

  sidebar.children.push_back(nav_label);
  sidebar.children.push_back(nav_bottom);

  Node title = node_with("title", NodeType::Label);
  title.layout.anchor = Anchor::TopLeft;
  title.layout.offset.x = fixed(16);
  title.layout.offset.y = fixed(16);
  title.layout.width = fixed(300);
  title.layout.height = fixed(32);
  title.text = "Settings";

  Node action = node_with("actionButton", NodeType::BevelButton);
  action.layout.anchor = Anchor::TopLeft;
  action.layout.offset.x = fixed(16);
  action.layout.offset.y = fixed(64);
  action.layout.width = fixed(120);
  action.layout.height = fixed(48);
  action.text = "Apply";

  Node banner = node_with("centerBanner", NodeType::Label);
  banner.layout.anchor = Anchor::Top;
  banner.layout.offset.y = fixed(200);
  banner.layout.width = fixed(400);
  banner.layout.height = fixed(60);
  banner.text = "Welcome";

  Node status = node_with("status", NodeType::Label);
  status.layout.anchor = Anchor::BottomRight;
  status.layout.offset.x = fixed(16);
  status.layout.offset.y = fixed(16);
  status.layout.width = fixed(180);
  status.layout.height = fixed(24);
  status.text = "Ready";

  root.children.push_back(sidebar);
  root.children.push_back(title);
  root.children.push_back(action);
  root.children.push_back(banner);
  root.children.push_back(status);
  return root;
}

void test_locale_tags() {
  CHECK(is_rtl_locale("ar"));
  CHECK(is_rtl_locale("he"));
  CHECK(is_rtl_locale("fa"));
  CHECK(is_rtl_locale("ur"));
  CHECK(is_rtl_locale("ar-EG"));
  CHECK(is_rtl_locale("he_IL"));
  CHECK(is_rtl_locale("fa-IR"));
  CHECK(is_rtl_locale("ur_PK"));
  CHECK(is_rtl_locale("AR-eg"));

  CHECK(!is_rtl_locale("en"));
  CHECK(!is_rtl_locale("en-US"));
  CHECK(!is_rtl_locale("zh"));
  CHECK(!is_rtl_locale("zh-CN"));
  CHECK(!is_rtl_locale("ja"));
  CHECK(!is_rtl_locale("ja-JP"));
  CHECK(!is_rtl_locale(""));
  CHECK(!is_rtl_locale("arabic"));
  CHECK(!is_rtl_locale("arb"));
}

void test_anchor_mirroring() {
  CHECK(mirror_anchor(Anchor::TopLeft) == Anchor::TopRight);
  CHECK(mirror_anchor(Anchor::TopRight) == Anchor::TopLeft);
  CHECK(mirror_anchor(Anchor::Left) == Anchor::Right);
  CHECK(mirror_anchor(Anchor::Right) == Anchor::Left);
  CHECK(mirror_anchor(Anchor::BottomLeft) == Anchor::BottomRight);
  CHECK(mirror_anchor(Anchor::BottomRight) == Anchor::BottomLeft);
  CHECK(mirror_anchor(Anchor::Top) == Anchor::Top);
  CHECK(mirror_anchor(Anchor::Center) == Anchor::Center);
  CHECK(mirror_anchor(Anchor::Bottom) == Anchor::Bottom);
  CHECK(mirror_anchor(Anchor::Stretch) == Anchor::Stretch);

  constexpr Anchor kAllAnchors[] = {
      Anchor::TopLeft,  Anchor::Top,        Anchor::TopRight,   Anchor::Left,
      Anchor::Center,   Anchor::Right,      Anchor::BottomLeft, Anchor::Bottom,
      Anchor::BottomRight, Anchor::Stretch};
  for (Anchor anchor : kAllAnchors) CHECK(mirror_anchor(mirror_anchor(anchor)) == anchor);
}

void test_rtl_mirroring() {
  const DevicePreset* hd = find_preset("hd_720p");
  CHECK(hd != nullptr);
  if (hd == nullptr) return;

  const Node root = demo_document();
  const PreviewFrame frame = render_preview(root, *hd);
  CHECK(frame.ok());
  CHECK(frame.nodes.size() == 8);
  if (!frame.ok() || frame.nodes.size() != 8) return;

  const PreviewNode* source_sidebar = frame.node("sidebar");
  CHECK(source_sidebar != nullptr);
  if (source_sidebar != nullptr) {
    CHECK(near(source_sidebar->bounds.x, 0.0));
    CHECK(near(source_sidebar->bounds.w, 240.0));
  }

  const MirroredFrame mirrored = mirror_document(root, *hd, LayoutDirection::Rtl);
  CHECK(mirrored.ok());
  CHECK(mirrored.nodes.size() == frame.nodes.size());
  CHECK(near(mirrored.viewport.w, 1280.0));
  CHECK(near(mirrored.viewport.h, 720.0));
  if (!mirrored.ok() || mirrored.nodes.size() != frame.nodes.size()) return;

  // A left-anchored 240 dp sidebar lands at 1280 - 240 = 1040.
  const PreviewNode* sidebar = mirrored.node("sidebar");
  CHECK(sidebar != nullptr);
  if (sidebar != nullptr) {
    CHECK(near(sidebar->bounds.x, 1040.0));
    CHECK(near(sidebar->bounds.w, 240.0));
    CHECK(near(sidebar->bounds.y, 0.0));
    CHECK(near(sidebar->bounds.h, 720.0));
  }

  // The top-left button becomes a top-right button with the same inset.
  const PreviewNode* button = mirrored.node("actionButton");
  CHECK(button != nullptr);
  if (button != nullptr) {
    CHECK(near(button->bounds.x, 1144.0));
    CHECK(near(button->bounds.y, 64.0));
    CHECK(near(button->bounds.w, 120.0));
    CHECK(near(button->bounds.h, 48.0));
    CHECK(near(1280.0 - (button->bounds.x + button->bounds.w), 16.0));
  }

  // Horizontal centering and bottom-right stay put or flip as expected.
  const PreviewNode* banner = mirrored.node("centerBanner");
  CHECK(banner != nullptr && near(banner->bounds.x, 440.0));
  const PreviewNode* status = mirrored.node("status");
  CHECK(status != nullptr && near(status->bounds.x, 16.0));
  const PreviewNode* nav = mirrored.node("navLabel");
  CHECK(nav != nullptr && near(nav->bounds.x, 1072.0));

  // Ids, pre-order, sizes, text and visibility survive; only x is reflected.
  const char* const kExpectedOrder[] = {"root",   "sidebar",    "navLabel", "navBottom",
                                        "title",  "actionButton", "centerBanner", "status"};
  for (std::size_t i = 0; i < mirrored.nodes.size(); ++i) {
    CHECK(mirrored.nodes[i].id == kExpectedOrder[i]);
    CHECK(mirrored.nodes[i].id == frame.nodes[i].id);
    CHECK(mirrored.nodes[i].type == frame.nodes[i].type);
    CHECK(mirrored.nodes[i].text == frame.nodes[i].text);
    CHECK(mirrored.nodes[i].visible == frame.nodes[i].visible);
    CHECK(near(mirrored.nodes[i].bounds.y, frame.nodes[i].bounds.y));
    CHECK(near(mirrored.nodes[i].bounds.w, frame.nodes[i].bounds.w));
    CHECK(near(mirrored.nodes[i].bounds.h, frame.nodes[i].bounds.h));
    CHECK(near(mirrored.nodes[i].bounds.x,
               1280.0 - (frame.nodes[i].bounds.x + frame.nodes[i].bounds.w)));
  }
  CHECK(mirrored.node("nope") == nullptr);
  const PreviewNode* title = mirrored.node("title");
  CHECK(title != nullptr && title->text == "Settings");

  // Nothing is clipped: every mirrored box stays inside the dp viewport.
  for (const PreviewNode& node : mirrored.nodes) {
    CHECK(node.bounds.x >= -1e-9);
    CHECK(node.bounds.x + node.bounds.w <= mirrored.viewport.w + 1e-9);
    CHECK(node.bounds.y >= -1e-9);
    CHECK(node.bounds.y + node.bounds.h <= mirrored.viewport.h + 1e-9);
  }

  // mirror_frame on the same solved frame is exactly the Rtl document path.
  const MirroredFrame direct = mirror_frame(frame);
  CHECK(direct.ok());
  CHECK(same_nodes(direct.nodes, mirrored.nodes));
  CHECK(near(direct.viewport.w, mirrored.viewport.w));
  CHECK(near(direct.viewport.h, mirrored.viewport.h));
}

void test_ltr_is_unchanged() {
  const DevicePreset* hd = find_preset("hd_720p");
  CHECK(hd != nullptr);
  if (hd == nullptr) return;

  const Node root = demo_document();
  const PreviewFrame frame = render_preview(root, *hd);
  CHECK(frame.ok());
  if (!frame.ok()) return;

  const MirroredFrame ltr = mirror_document(root, *hd, LayoutDirection::Ltr);
  CHECK(ltr.ok());
  CHECK(same_nodes(ltr.nodes, frame.nodes));
  CHECK(ltr.nodes.size() == frame.nodes.size());
  CHECK(near(ltr.viewport.w, 1280.0));
  CHECK(near(ltr.viewport.h, 720.0));
  for (std::size_t i = 0; i < ltr.nodes.size() && i < frame.nodes.size(); ++i)
    CHECK(ltr.nodes[i].bounds.x == frame.nodes[i].bounds.x);

  const PreviewNode* sidebar = ltr.node("sidebar");
  CHECK(sidebar != nullptr && sidebar->bounds.x == 0.0);
}

void test_errored_frames_stay_errors() {
  const DevicePreset* hd = find_preset("hd_720p");
  CHECK(hd != nullptr);
  if (hd == nullptr) return;

  Node root = node_with("root", NodeType::Panel);
  Node bad = node_with("bad", NodeType::Label);
  bad.layout.constraints = {"bad.top == nope.height +"};
  root.children.push_back(bad);

  const PreviewFrame broken = render_preview(root, *hd);
  CHECK(!broken.ok());
  CHECK(broken.error.has_value());
  CHECK(broken.nodes.empty());

  const MirroredFrame mirrored = mirror_frame(broken);
  CHECK(!mirrored.ok());
  CHECK(mirrored.error.has_value());
  CHECK(mirrored.nodes.empty());
  CHECK(near(mirrored.viewport.w, 1280.0));
  if (broken.error.has_value() && mirrored.error.has_value()) {
    CHECK(mirrored.error->code == broken.error->code);
    CHECK(mirrored.error->path == broken.error->path);
  }

  const MirroredFrame via_document = mirror_document(root, *hd, LayoutDirection::Rtl);
  CHECK(!via_document.ok());
  CHECK(via_document.nodes.empty());

  // A hand-built errored frame is rejected even if it carries stray nodes.
  PreviewFrame stray;
  stray.preset = *hd;
  PreviewNode ghost;
  ghost.id = "ghost";
  stray.nodes.push_back(ghost);
  stray.error = LayoutError{LayoutErrorCode::unknown_node, "ghost", "unknown node"};
  const MirroredFrame rejected = mirror_frame(stray);
  CHECK(!rejected.ok());
  CHECK(rejected.nodes.empty());
  CHECK(rejected.error.has_value() &&
        rejected.error->code == LayoutErrorCode::unknown_node);
}

}  // namespace

int main() {
  test_locale_tags();
  test_anchor_mirroring();
  test_rtl_mirroring();
  test_ltr_is_unchanged();
  test_errored_frames_stay_errors();
  if (failures != 0) {
    std::fprintf(stderr, "ui_rtl_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_rtl_test: all checks passed\n");
  return 0;
}
