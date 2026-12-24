#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// One nesting limit shared by the solver, editor and binary loader so the text
// and binary paths cannot drift apart.
inline constexpr std::size_t kMaxUiTreeDepth = 32;

// STU-01: the `.ui.json` node schema. The maker emits this document; the
// parser turns it into typed nodes so the layout solver (STU-02) and the
// retained-mode runtime never see raw property soup. The parser accepts
// exactly the schema in docs/plan/13-ui-maker.md: A-tier and AA node types,
// fixed/percent/fill sizes, and string bindings that the Mute compiler
// resolves later against `@state` symbols.

enum class NodeType : std::uint8_t {
  // A-tier: shipped with the first release.
  Panel,
  Label,
  Image,
  BevelButton,
  GlossInput,
  Checkbox,
  Radio,
  ComboBox,
  Slider,
  ProgressBar,
  Scrollbar,
  ListView,
  InventoryGrid,
  TabStrip,
  Tooltip,
  Dialog,
  WindowFrame,
  TitleBar,
  // AA tier: accessibility and advanced surfaces.
  RichText,
  TreeView,
  MenuBar,
  SplitPane,
  Carousel,
  ColorPicker,
  FilePicker,
  Graph,
  VideoSurface,
  ToastArea,
};

[[nodiscard]] const char* node_type_name(NodeType type);
// "Panel", "BevelButton", ... — the exact spelling `.ui.json` uses.
[[nodiscard]] std::optional<NodeType> node_type_from_name(std::string_view name);

enum class Anchor : std::uint8_t {
  TopLeft,
  Top,
  TopRight,
  Left,
  Center,
  Right,
  BottomLeft,
  Bottom,
  BottomRight,
  Stretch,
};

// Fixed pixels, a percentage of the parent box, or the remaining space.
// Percent is kept as an integer: the solver is resolution-independent and
// pixel tests must reproduce it exactly.
enum class SizeKind : std::uint8_t { Fixed, Percent, Fill };
struct Size {
  SizeKind kind = SizeKind::Fixed;
  std::int32_t px = 0;
  std::int32_t percent = 0;

  [[nodiscard]] bool operator==(const Size&) const = default;
};

struct Offset {
  Size x{};
  Size y{};

  [[nodiscard]] bool operator==(const Offset&) const = default;
};

struct EdgeInsets {
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] bool operator==(const EdgeInsets&) const = default;
};

struct NineSlice {
  std::string image;
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] bool operator==(const NineSlice&) const = default;
};

struct Style {
  std::string theme;  // theme id from studio/shared/themes
  bool bevel = false;
  EdgeInsets padding{};
  EdgeInsets margin{};
  std::optional<NineSlice> nine_slice;

  [[nodiscard]] bool operator==(const Style&) const = default;
};

// Constraint relations (`"a.right == b.left"`) stay raw strings here: reading
// them into the solver graph is STU-02's job, and a malformed relation must
// fail there with a solver location.
struct Layout {
  Anchor anchor = Anchor::TopLeft;
  Offset offset{};
  Size width{};
  Size height{};
  std::optional<Size> min_width;
  std::optional<Size> min_height;
  std::optional<Size> max_width;
  std::optional<Size> max_height;
  std::vector<std::string> constraints;

  [[nodiscard]] bool operator==(const Layout&) const = default;
};

struct EventBinding {
  std::string event;  // "onClick" for now; the schema grows downward
  std::string handler;

  [[nodiscard]] bool operator==(const EventBinding&) const = default;
};

struct Node {
  std::string id;
  NodeType type = NodeType::Panel;
  Layout layout;
  Style style;
  std::string text;
  std::string font;
  std::string bind;          // one-way read: label follows `@state var score`
  std::string bind_two_way;  // input edits a writable `@state` field
  std::string visible;       // boolean expression over `@state`
  std::string list_source;   // grid/list repeats from this collection
  std::int32_t columns = 0;  // InventoryGrid
  std::vector<EventBinding> events;
  std::vector<Node> children;

  [[nodiscard]] bool operator==(const Node&) const = default;
};

struct UiDocument {
  Node root;

  [[nodiscard]] bool operator==(const UiDocument&) const = default;
};

enum class UiDocErrorCode : std::uint8_t {
  ok = 0,
  invalid_json,
  root_not_object,
  missing_id,
  duplicate_id,
  unknown_type,
  invalid_anchor,
  invalid_size,
  invalid_property_type,
  invalid_events,
  invalid_style,
};

struct UiDocError {
  UiDocErrorCode code = UiDocErrorCode::invalid_json;
  std::string path;  // e.g. "root.children[1].layout.width"
  std::string detail;
};

struct UiDocResult {
  UiDocument document;
  std::vector<std::string> warnings;  // unknown keys, so forward-compat drift is visible
  std::optional<UiDocError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
};

[[nodiscard]] UiDocResult parse_ui_document(std::string_view text);

}  // namespace poko::studio
