// STU-07: live preview and device presets. Asserts the preset table (an
// Android portrait phone and a 720p landscape target), that the preview solves
// the document at the preset's dp viewport and reports the frame's pixel size
// from the scale, and that a broken document surfaces the layout error instead
// of a frame.
#include "poko/studio/ui_preview.hpp"

#include <cstdio>
#include <string>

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

void test_presets() {
  const std::vector<DevicePreset>& presets = device_presets();
  CHECK(presets.size() == 2);
  CHECK(find_preset("android_phone") != nullptr);
  CHECK(find_preset("hd_720p") != nullptr);
  CHECK(find_preset("nope") == nullptr);

  const DevicePreset* phone = find_preset("android_phone");
  if (phone != nullptr) {
    CHECK(phone->width == 360.0);
    CHECK(phone->height == 800.0);
    CHECK(phone->scale == 3.0);
    CHECK(phone->pixel_width() == 1080.0);
    CHECK(phone->pixel_height() == 2400.0);
  }
  const DevicePreset* hd = find_preset("hd_720p");
  if (hd != nullptr) {
    CHECK(hd->width == 1280.0);
    CHECK(hd->height == 720.0);
    CHECK(hd->scale == 1.0);
    CHECK(hd->pixel_width() == 1280.0);
    CHECK(hd->pixel_height() == 720.0);
  }
}

void test_android_preview() {
  const DevicePreset* phone = find_preset("android_phone");
  CHECK(phone != nullptr);
  if (phone == nullptr) return;

  // Root fills the 360x800 dp viewport; a label and a button stack under an
  // explicit-anchor panel.
  Node root = node_with("root", NodeType::Panel);
  Node title = node_with("title", NodeType::Label);
  title.layout.anchor = Anchor::Top;
  title.layout.offset.y = fixed(24);
  title.layout.height = fixed(32);
  title.text = "Shop";
  Node buy = node_with("buyButton", NodeType::BevelButton);
  buy.layout.anchor = Anchor::Bottom;
  buy.layout.offset.y = fixed(16);
  buy.layout.offset.x = fixed(16);
  buy.layout.width = fixed(120);
  buy.layout.height = fixed(48);
  buy.text = "Buy";
  root.children.push_back(title);
  root.children.push_back(buy);

  const PreviewFrame frame = render_preview(root, *phone);
  CHECK(frame.ok());
  CHECK(frame.preset == *phone);
  CHECK(frame.pixel_width == 1080.0);
  CHECK(frame.pixel_height == 2400.0);
  CHECK(frame.nodes.size() == 3);
  if (!frame.ok() || frame.nodes.size() != 3) return;

  CHECK(frame.nodes[0].id == "root");
  CHECK(frame.nodes[0].bounds.w == 360.0);
  CHECK(frame.nodes[0].bounds.h == 800.0);
  CHECK(frame.nodes[1].id == "title");
  CHECK(frame.nodes[1].text == "Shop");
  CHECK(frame.nodes[1].bounds.y == 24);
  CHECK(frame.nodes[1].bounds.h == 32);
  CHECK(frame.nodes[2].id == "buyButton");
  CHECK(frame.nodes[2].bounds.h == 48);
  CHECK(frame.nodes[2].bounds.y == 800 - 16 - 48);

  const PreviewNode* found = frame.node("buyButton");
  CHECK(found != nullptr);
  CHECK(found != nullptr && found->bounds.w == 120);
  CHECK(frame.node("nope") == nullptr);
}

void test_720p_preview() {
  const DevicePreset* hd = find_preset("hd_720p");
  CHECK(hd != nullptr);
  if (hd == nullptr) return;

  Node root = node_with("root", NodeType::Panel);
  Node side = node_with("sidebar", NodeType::Panel);
  side.layout.anchor = Anchor::Left;
  side.layout.width = fixed(240);
  side.layout.height = Size{SizeKind::Fill, 0, 0};
  root.children.push_back(side);

  const PreviewFrame frame = render_preview(root, *hd);
  CHECK(frame.ok());
  CHECK(frame.pixel_width == 1280.0);
  CHECK(frame.pixel_height == 720.0);
  if (frame.nodes.size() != 2) return;
  CHECK(frame.nodes[1].bounds.w == 240);
  CHECK(frame.nodes[1].bounds.h == 720);
}

void test_broken_document() {
  const DevicePreset* phone = find_preset("android_phone");
  CHECK(phone != nullptr);
  if (phone == nullptr) return;

  Node root = node_with("root", NodeType::Panel);
  Node bad = node_with("bad", NodeType::Label);
  bad.layout.constraints = {"bad.top == nope.height +"};
  root.children.push_back(bad);

  const PreviewFrame frame = render_preview(root, *phone);
  CHECK(!frame.ok());
  CHECK(frame.error->path == "bad.layout.constraints[0]");
  CHECK(frame.error->code == LayoutErrorCode::malformed_constraint);
  CHECK(frame.nodes.empty());
}

void test_fractional_scale_keeps_dp_bounds() {
  Node root = node_with("root", NodeType::Panel);
  Node badge = node_with("badge", NodeType::Label);
  badge.layout.anchor = Anchor::Top;
  badge.layout.offset.y = fixed(16);
  badge.layout.width = fixed(120);
  badge.layout.height = fixed(48);
  badge.text = "New";
  root.children.push_back(badge);

  DevicePreset custom;
  custom.name = "custom_2_5";
  custom.width = 400.0;
  custom.height = 800.0;
  custom.scale = 2.5;

  const PreviewFrame frame = render_preview(root, custom);
  CHECK(frame.ok());
  CHECK(frame.pixel_width == 1000.0);
  CHECK(frame.pixel_height == 2000.0);
  CHECK(frame.nodes.size() == 2);
  if (!frame.ok() || frame.nodes.size() != 2) return;
  CHECK(frame.nodes[0].bounds.w == 400.0);
  CHECK(frame.nodes[0].bounds.h == 800.0);
  CHECK(frame.nodes[1].bounds.w == 120.0);
  CHECK(frame.nodes[1].bounds.h == 48.0);
  CHECK(frame.nodes[1].bounds.y == 16.0);
}

}  // namespace

int main() {
  test_presets();
  test_android_preview();
  test_720p_preview();
  test_broken_document();
  test_fractional_scale_keeps_dp_bounds();
  if (failures != 0) {
    std::fprintf(stderr, "ui_preview_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_preview_test: all checks passed\n");
  return 0;
}
