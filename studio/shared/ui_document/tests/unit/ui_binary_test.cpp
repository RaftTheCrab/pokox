// STU-09: binary UI payload. Asserts that a three-node document with styles,
// offsets, anchors, optionals, constraints, events and bindings round-trips
// through compile_document/load_document; that the blob starts with PKUI and
// carries a deduplicated string table; that compiling twice is byte-identical;
// that the hash survives the load; and that bad magic, a bumped version,
// truncation, a bad string index, a zero node count and trailing bytes each
// fail with their own code and no root.
#include "poko/studio/ui_binary.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <set>
#include <span>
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

constexpr const char* kRepeatedBinding = "@state.currentBreadTitle";

Size fixed(std::int32_t px) {
  Size size;
  size.kind = SizeKind::Fixed;
  size.px = px;
  return size;
}

Size percent(std::int32_t value) {
  Size size;
  size.kind = SizeKind::Percent;
  size.percent = value;
  return size;
}

Size fill() {
  Size size;
  size.kind = SizeKind::Fill;
  return size;
}

Node build_document() {
  Node root;
  root.id = "root";
  root.type = NodeType::Panel;
  root.layout.anchor = Anchor::Stretch;
  root.layout.offset.x = percent(0);
  root.layout.offset.y = percent(0);
  root.layout.width = fill();
  root.layout.height = fill();
  root.layout.min_width = fixed(320);
  root.layout.max_height = fixed(1200);
  root.layout.constraints = {"root.width >= 320"};
  root.style.theme = "bakery";
  root.style.padding = EdgeInsets{12, 12, 12, 12};
  root.style.margin = EdgeInsets{0, 0, 0, 0};
  root.style.nine_slice = NineSlice{"panel_bakery.png", 8, 8, 8, 8};
  root.bind = kRepeatedBinding;

  Node title;
  title.id = "title";
  title.type = NodeType::Label;
  title.layout.anchor = Anchor::Top;
  title.layout.offset.x = fixed(24);
  title.layout.offset.y = percent(10);
  title.layout.width = fill();
  title.layout.height = fixed(32);
  title.layout.min_width = fixed(40);
  title.layout.max_width = percent(80);
  title.layout.constraints = {"title.left == root.left + 24",
                              "title.right == root.right - 24"};
  title.style.theme = "bakery";
  title.style.padding = EdgeInsets{4, 2, 4, 2};
  title.text = "Fresh sourdough";
  title.font = "display";
  title.bind = kRepeatedBinding;
  title.visible = "@state.visibleLabelExpression";

  Node buy;
  buy.id = "buy";
  buy.type = NodeType::BevelButton;
  buy.layout.anchor = Anchor::BottomRight;
  buy.layout.offset.x = percent(50);
  buy.layout.offset.y = fixed(-16);
  buy.layout.width = fixed(120);
  buy.layout.height = fixed(48);
  buy.layout.max_width = fixed(240);
  buy.style.theme = "bakery";
  buy.style.bevel = true;
  buy.style.nine_slice = NineSlice{"button_bakery_pressed.png", 6, 4, 6, 4};
  buy.text = "Buy";
  buy.bind = kRepeatedBinding;
  buy.bind_two_way = "@state.quantity";
  buy.visible = "@state.ready";
  buy.columns = 3;
  buy.list_source = "bakery.items";
  buy.events = {EventBinding{"onClick", "purchase"}, EventBinding{"onLongPress", "preview"}};

  root.children = {title, buy};
  return root;
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint32_t>(bytes[offset]) |
         (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
         (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
         (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
  bytes[offset] = static_cast<std::uint8_t>(value & 0xffU);
  bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
  bytes[offset + 2] = static_cast<std::uint8_t>((value >> 16U) & 0xffU);
  bytes[offset + 3] = static_cast<std::uint8_t>((value >> 24U) & 0xffU);
}

std::uint64_t fnv1a64(const std::vector<std::uint8_t>& bytes) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const std::uint8_t byte : bytes) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::size_t node_table_offset(const std::vector<std::uint8_t>& bytes) {
  const std::uint32_t string_count = read_u32(bytes, 10);
  std::size_t offset = 14;
  for (std::uint32_t i = 0; i < string_count; ++i) {
    const std::uint32_t length = read_u32(bytes, offset);
    offset += 4 + static_cast<std::size_t>(length);
  }
  return offset;
}

std::size_t count_string_refs(const Node& node) {
  std::size_t count = 8 + node.layout.constraints.size() + node.style.nine_slice.has_value();
  count += node.events.size() * 2;
  for (const Node& child : node.children) count += count_string_refs(child);
  return count;
}

void collect_unique_strings(const Node& node, std::set<std::string>& out) {
  out.insert(node.id);
  for (const std::string& constraint : node.layout.constraints) out.insert(constraint);
  out.insert(node.style.theme);
  if (node.style.nine_slice) out.insert(node.style.nine_slice->image);
  out.insert(node.text);
  out.insert(node.font);
  out.insert(node.bind);
  out.insert(node.bind_two_way);
  out.insert(node.visible);
  out.insert(node.list_source);
  for (const EventBinding& event : node.events) {
    out.insert(event.event);
    out.insert(event.handler);
  }
  for (const Node& child : node.children) collect_unique_strings(child, out);
}

void check_error(const std::vector<std::uint8_t>& bytes, const char* code) {
  const BinaryLoadResult result = load_document(bytes);
  CHECK(!result.ok());
  CHECK(!result.root.has_value());
  CHECK(result.error.has_value());
  if (!result.error) return;
  CHECK(result.error->code == code);
  if (result.error->code != code)
    std::fprintf(stderr, "  expected %s, got %s\n", code, result.error->code.c_str());
}

void test_round_trip(const Node& root, const BinaryDocument& compiled) {
  CHECK(compiled.bytes.size() > 14);
  if (compiled.bytes.size() <= 14) return;
  CHECK(compiled.bytes[0] == 'P');
  CHECK(compiled.bytes[1] == 'K');
  CHECK(compiled.bytes[2] == 'U');
  CHECK(compiled.bytes[3] == 'I');
  CHECK(compiled.bytes[4] == 1);
  CHECK(compiled.bytes[5] == 0);
  CHECK(read_u32(compiled.bytes, 6) == 3);
  CHECK(read_u32(compiled.bytes, 10) > 0);
  CHECK(compiled.hash == fnv1a64(compiled.bytes));

  const BinaryLoadResult loaded = load_document(compiled.bytes);
  CHECK(loaded.ok());
  CHECK(loaded.root.has_value());
  CHECK(!loaded.error.has_value());
  CHECK(loaded.hash == compiled.hash);
  if (!loaded.root) return;

  CHECK(*loaded.root == root);
  CHECK(loaded.root->style.nine_slice.has_value());
  if (loaded.root->style.nine_slice)
    CHECK(loaded.root->style.nine_slice->image == "panel_bakery.png");
  CHECK(loaded.root->children.size() == 2);
  if (loaded.root->children.size() != 2) return;

  const Node& title = loaded.root->children[0];
  const Node& buy = loaded.root->children[1];
  CHECK(title.layout.anchor == Anchor::Top);
  CHECK(title.layout.offset.y.kind == SizeKind::Percent);
  CHECK(title.layout.offset.y.percent == 10);
  CHECK(title.layout.min_width.has_value());
  CHECK(title.layout.max_width.has_value());
  CHECK(buy.layout.anchor == Anchor::BottomRight);
  CHECK(buy.layout.max_width.has_value());
  CHECK(buy.events.size() == 2);
  if (buy.events.size() == 2) {
    const EventBinding expected{"onClick", "purchase"};
    CHECK(buy.events[0] == expected);
  }
  CHECK(buy.columns == 3);
}

void test_determinism(const Node& root, const BinaryDocument& compiled) {
  const BinaryDocument again = compile_document(root);
  CHECK(again.bytes == compiled.bytes);
  CHECK(again.hash == compiled.hash);

  const BinaryLoadResult first = load_document(compiled.bytes);
  const BinaryLoadResult second = load_document(compiled.bytes);
  CHECK(first.ok());
  CHECK(second.ok());
  if (first.root && second.root) CHECK(*first.root == *second.root);
}

void test_string_table(const Node& root, const BinaryDocument& compiled) {
  std::set<std::string> unique;
  collect_unique_strings(root, unique);
  CHECK(count_string_refs(root) > unique.size());
  CHECK(static_cast<std::size_t>(read_u32(compiled.bytes, 10)) == unique.size());

  Node distinct = root;
  distinct.bind = "@state.currentBreadTitlX";
  if (distinct.children.size() == 2) {
    distinct.children[0].bind = "@state.currentBreadTitlY";
    distinct.children[1].bind = "@state.currentBreadTitlZ";
  }
  CHECK(distinct.bind.size() == root.bind.size());
  const BinaryDocument spread = compile_document(distinct);
  CHECK(spread.bytes.size() > compiled.bytes.size());
}

void test_repeated_id() {
  Node root;
  root.id = "repeatedNodeIdentifierValue";
  Node first;
  first.id = root.id;
  Node second;
  second.id = root.id;
  root.children = {first, second};

  const BinaryDocument document = compile_document(root);
  CHECK(read_u32(document.bytes, 6) == 3);
  CHECK(read_u32(document.bytes, 10) == 2);
  const BinaryLoadResult loaded = load_document(document.bytes);
  CHECK(!loaded.ok());
  CHECK(loaded.error && loaded.error->code == "duplicate_id");
  CHECK(!loaded.root);
}

void test_empty_id() {
  Node root;
  const BinaryDocument document = compile_document(root);
  const BinaryLoadResult loaded = load_document(document.bytes);
  CHECK(!loaded.ok());
  CHECK(loaded.error && loaded.error->code == "empty_id");
  CHECK(!loaded.root);
}

void build_chain(Node& node, int depth, int limit) {
  if (depth >= limit) return;
  Node child;
  child.id = "chainNode" + std::to_string(depth);
  node.children.push_back(std::move(child));
  build_chain(node.children.back(), depth + 1, limit);
}

void test_depth_limit() {
  Node at_limit;
  at_limit.id = "depthRootNode";
  build_chain(at_limit, 0, 32);
  const BinaryDocument allowed = compile_document(at_limit);
  const BinaryLoadResult loaded_at_limit = load_document(allowed.bytes);
  CHECK(loaded_at_limit.ok());
  CHECK(loaded_at_limit.root.has_value());

  Node too_deep;
  too_deep.id = "depthRootNode";
  build_chain(too_deep, 0, 33);
  const BinaryDocument document = compile_document(too_deep);
  const BinaryLoadResult loaded = load_document(document.bytes);
  CHECK(!loaded.ok());
  CHECK(loaded.error && loaded.error->code == "depth_limit");
  CHECK(!loaded.root);
}

void test_string_budget() {
  Node root;
  root.id = "budgetRootNode";
  const std::string repeated(4096, 'x');
  for (int i = 0; i < 200; ++i) {
    Node child;
    child.id = "budgetChild" + std::to_string(i);
    child.bind = repeated;
    root.children.push_back(std::move(child));
  }
  const BinaryDocument document = compile_document(root);
  const BinaryLoadResult loaded = load_document(document.bytes);
  CHECK(!loaded.ok());
  CHECK(loaded.error && loaded.error->code == "string_budget");
  CHECK(!loaded.root);
}

void test_truncation(const BinaryDocument& compiled) {
  const std::size_t table_offset = node_table_offset(compiled.bytes);
  const std::size_t size = compiled.bytes.size();
  const std::vector<std::size_t> cuts{0,          1,          2,          3,
                                      4,          5,          6,          7,
                                      10,         11,         12,         13,
                                      14,         15,         16,         20,
                                      24,         32,         table_offset - 1,
                                      table_offset,           table_offset + 1,
                                      table_offset + 3,       size / 2,
                                      size - 1};
  for (const std::size_t cut : cuts) {
    if (cut >= size) continue;
    const std::span<const std::uint8_t> slice(compiled.bytes.data(), cut);
    const BinaryLoadResult truncated = load_document(slice);
    CHECK(!truncated.ok());
    CHECK(!truncated.root.has_value());
    CHECK(truncated.error.has_value());
    if (!truncated.error) continue;
    CHECK(truncated.error->code == "truncated");
    if (truncated.error->code != "truncated")
      std::fprintf(stderr, "  cut %zu: %s\n", cut, truncated.error->code.c_str());
  }
}

void test_corruption(const BinaryDocument& compiled) {
  std::vector<std::uint8_t> bad_magic = compiled.bytes;
  bad_magic[0] = 'X';
  check_error(bad_magic, "bad_magic");

  std::vector<std::uint8_t> bad_version = compiled.bytes;
  bad_version[4] = 2;
  bad_version[5] = 0;
  check_error(bad_version, "unsupported_version");

  std::vector<std::uint8_t> trailing = compiled.bytes;
  trailing.push_back(0);
  check_error(trailing, "trailing_bytes");

  std::vector<std::uint8_t> bad_index = compiled.bytes;
  write_u32(bad_index, node_table_offset(compiled.bytes), 0xFFFFFFFFU);
  check_error(bad_index, "bad_string_index");

  std::vector<std::uint8_t> no_nodes = compiled.bytes;
  write_u32(no_nodes, 6, 0);
  check_error(no_nodes, "bad_node_count");
}

}  // namespace

int main() {
  const Node root = build_document();
  const BinaryDocument compiled = compile_document(root);

  test_round_trip(root, compiled);
  test_determinism(root, compiled);
  test_string_table(root, compiled);
  test_repeated_id();
  test_empty_id();
  test_depth_limit();
  test_string_budget();
  test_truncation(compiled);
  test_corruption(compiled);

  if (failures != 0) {
    std::fprintf(stderr, "ui_binary_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_binary_test: all checks passed\n");
  return 0;
}
