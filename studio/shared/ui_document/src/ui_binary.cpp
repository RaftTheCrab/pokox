#include "poko/studio/ui_binary.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace poko::studio {

namespace {

constexpr std::string_view kMagic = "PKUI";
constexpr std::uint16_t kFormatVersion = 1;
constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

using Strings = std::vector<std::string_view>;

std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes) {
  std::uint64_t hash = kFnvOffsetBasis;
  for (const std::uint8_t byte : bytes) {
    hash ^= byte;
    hash *= kFnvPrime;
  }
  return hash;
}

class Writer {
 public:
  void u8(std::uint8_t value) { bytes_.push_back(value); }

  void u16(std::uint16_t value) {
    u8(static_cast<std::uint8_t>(value & 0xffU));
    u8(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
  }

  void u32(std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
      u8(static_cast<std::uint8_t>((value >> shift) & 0xffU));
  }

  void i32(std::int32_t value) { u32(static_cast<std::uint32_t>(value)); }

  void raw(std::string_view text) {
    for (const char ch : text) bytes_.push_back(static_cast<std::uint8_t>(ch));
  }

  [[nodiscard]] std::vector<std::uint8_t> take() { return std::move(bytes_); }

 private:
  std::vector<std::uint8_t> bytes_;
};

class Reader {
 public:
  explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

  [[nodiscard]] bool failed() const { return error_.has_value(); }
  [[nodiscard]] std::size_t offset() const { return pos_; }
  [[nodiscard]] std::size_t remaining() const { return bytes_.size() - pos_; }
  [[nodiscard]] const std::optional<BinaryError>& error() const { return error_; }

  void set_string_budget(std::size_t limit) { string_budget_ = limit; }

  bool spend_string_bytes(std::size_t count, std::size_t offset) {
    if (error_) return false;
    if (count > string_budget_ - string_used_) {
      fail_at("string_budget", "decoded strings exceed the document budget", offset);
      return false;
    }
    string_used_ += count;
    return true;
  }

  std::uint8_t u8() {
    if (!ensure(1)) return 0;
    return bytes_[pos_++];
  }

  std::uint16_t u16() {
    if (!ensure(2)) return 0;
    const auto low = static_cast<std::uint16_t>(bytes_[pos_]);
    const auto high = static_cast<std::uint16_t>(bytes_[pos_ + 1]);
    pos_ += 2;
    return static_cast<std::uint16_t>(low | static_cast<std::uint16_t>(high << 8));
  }

  std::uint32_t u32() {
    if (!ensure(4)) return 0;
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < 32; shift += 8)
      value |= static_cast<std::uint32_t>(bytes_[pos_++]) << shift;
    return value;
  }

  std::int32_t i32() { return static_cast<std::int32_t>(u32()); }

  std::string_view string(std::size_t length) {
    if (!ensure(length)) return {};
    const char* data = reinterpret_cast<const char*>(bytes_.data() + pos_);
    pos_ += length;
    return std::string_view(data, length);
  }

  void fail(std::string code, std::string message) {
    fail_at(std::move(code), std::move(message), pos_);
  }

  void fail_at(std::string code, std::string message, std::size_t offset) {
    if (error_) return;
    error_ = BinaryError{std::move(code), std::move(message), offset};
  }

 private:
  [[nodiscard]] bool ensure(std::size_t count) {
    if (error_) return false;
    if (count <= bytes_.size() - pos_) return true;
    error_ = BinaryError{"truncated", "unexpected end of UI binary", pos_};
    return false;
  }

  std::span<const std::uint8_t> bytes_;
  std::size_t pos_ = 0;
  std::size_t string_budget_ = 0;
  std::size_t string_used_ = 0;
  std::optional<BinaryError> error_;
};

class StringTable {
 public:
  std::uint32_t intern(std::string_view text) {
    const auto found = index_.find(text);
    if (found != index_.end()) return found->second;
    entries_.emplace_back(text);
    const auto id = static_cast<std::uint32_t>(entries_.size() - 1);
    index_.emplace(std::string_view{entries_.back()}, id);
    return id;
  }

  [[nodiscard]] std::uint32_t index_of(std::string_view text) const {
    return index_.at(text);
  }

  [[nodiscard]] const std::deque<std::string>& entries() const { return entries_; }

 private:
  std::deque<std::string> entries_;
  std::unordered_map<std::string_view, std::uint32_t> index_;
};

std::size_t collect_strings(const Node& node, StringTable& strings) {
  std::size_t count = 1;
  strings.intern(node.id);
  for (const std::string& constraint : node.layout.constraints) strings.intern(constraint);
  strings.intern(node.style.theme);
  if (node.style.nine_slice) strings.intern(node.style.nine_slice->image);
  strings.intern(node.text);
  strings.intern(node.font);
  strings.intern(node.bind);
  strings.intern(node.bind_two_way);
  strings.intern(node.visible);
  strings.intern(node.list_source);
  for (const EventBinding& event : node.events) {
    strings.intern(event.event);
    strings.intern(event.handler);
  }
  for (const Node& child : node.children) count += collect_strings(child, strings);
  return count;
}

void write_ref(Writer& out, const StringTable& strings, std::string_view text) {
  out.u32(strings.index_of(text));
  out.u32(static_cast<std::uint32_t>(text.size()));
}

void write_size(Writer& out, const Size& size) {
  out.u8(static_cast<std::uint8_t>(size.kind));
  out.i32(size.px);
  out.i32(size.percent);
}

void write_optional_size(Writer& out, const std::optional<Size>& size) {
  out.u8(static_cast<std::uint8_t>(size.has_value() ? 1 : 0));
  if (size) write_size(out, *size);
}

void write_insets(Writer& out, const EdgeInsets& insets) {
  out.i32(insets.left);
  out.i32(insets.top);
  out.i32(insets.right);
  out.i32(insets.bottom);
}

void write_layout(Writer& out, const StringTable& strings, const Layout& layout) {
  out.u8(static_cast<std::uint8_t>(layout.anchor));
  write_size(out, layout.offset.x);
  write_size(out, layout.offset.y);
  write_size(out, layout.width);
  write_size(out, layout.height);
  write_optional_size(out, layout.min_width);
  write_optional_size(out, layout.min_height);
  write_optional_size(out, layout.max_width);
  write_optional_size(out, layout.max_height);
  out.u32(static_cast<std::uint32_t>(layout.constraints.size()));
  for (const std::string& constraint : layout.constraints) write_ref(out, strings, constraint);
}

void write_style(Writer& out, const StringTable& strings, const Style& style) {
  write_ref(out, strings, style.theme);
  out.u8(static_cast<std::uint8_t>(style.bevel ? 1 : 0));
  write_insets(out, style.padding);
  write_insets(out, style.margin);
  out.u8(static_cast<std::uint8_t>(style.nine_slice.has_value() ? 1 : 0));
  if (style.nine_slice) {
    const NineSlice& slice = *style.nine_slice;
    write_ref(out, strings, slice.image);
    out.i32(slice.left);
    out.i32(slice.top);
    out.i32(slice.right);
    out.i32(slice.bottom);
  }
}

void write_node(Writer& out, const StringTable& strings, const Node& node) {
  write_ref(out, strings, node.id);
  out.u8(static_cast<std::uint8_t>(node.type));
  write_layout(out, strings, node.layout);
  write_style(out, strings, node.style);
  write_ref(out, strings, node.text);
  write_ref(out, strings, node.font);
  write_ref(out, strings, node.bind);
  write_ref(out, strings, node.bind_two_way);
  write_ref(out, strings, node.visible);
  write_ref(out, strings, node.list_source);
  out.i32(node.columns);
  out.u32(static_cast<std::uint32_t>(node.events.size()));
  for (const EventBinding& event : node.events) {
    write_ref(out, strings, event.event);
    write_ref(out, strings, event.handler);
  }
  out.u32(static_cast<std::uint32_t>(node.children.size()));
  for (const Node& child : node.children) write_node(out, strings, child);
}

bool read_size(Reader& reader, Size& size) {
  size.kind = static_cast<SizeKind>(reader.u8());
  size.px = reader.i32();
  size.percent = reader.i32();
  if (reader.failed()) return false;
  if (static_cast<std::uint8_t>(size.kind) > static_cast<std::uint8_t>(SizeKind::Fill)) {
    reader.fail("bad_enum", "unknown size kind");
    return false;
  }
  return true;
}

bool read_optional_size(Reader& reader, std::optional<Size>& size) {
  const std::uint8_t present = reader.u8();
  if (reader.failed()) return false;
  if (present > 1) {
    reader.fail("bad_flag", "optional size flag must be 0 or 1");
    return false;
  }
  if (present == 0) {
    size.reset();
    return true;
  }
  Size value;
  if (!read_size(reader, value)) return false;
  size = value;
  return true;
}

bool read_ref(Reader& reader, const Strings& strings, std::string& text) {
  const std::size_t start = reader.offset();
  const std::uint32_t index = reader.u32();
  const std::uint32_t length = reader.u32();
  if (reader.failed()) return false;
  if (static_cast<std::size_t>(index) >= strings.size()) {
    reader.fail_at("bad_string_index",
                   "string index " + std::to_string(index) + " is outside the string table",
                   start);
    return false;
  }
  const std::string_view entry = strings[index];
  if (entry.size() != static_cast<std::size_t>(length)) {
    reader.fail_at("bad_string_length", "string length does not match its table entry", start);
    return false;
  }
  if (!reader.spend_string_bytes(entry.size(), start)) return false;
  if (entry.empty())
    text.clear();
  else
    text.assign(entry.data(), entry.size());
  return true;
}

bool read_insets(Reader& reader, EdgeInsets& insets) {
  insets.left = reader.i32();
  insets.top = reader.i32();
  insets.right = reader.i32();
  insets.bottom = reader.i32();
  return !reader.failed();
}

bool read_layout(Reader& reader, const Strings& strings, Layout& layout) {
  layout.anchor = static_cast<Anchor>(reader.u8());
  if (reader.failed()) return false;
  if (static_cast<std::uint8_t>(layout.anchor) > static_cast<std::uint8_t>(Anchor::Stretch)) {
    reader.fail("bad_enum", "unknown anchor");
    return false;
  }
  if (!read_size(reader, layout.offset.x)) return false;
  if (!read_size(reader, layout.offset.y)) return false;
  if (!read_size(reader, layout.width)) return false;
  if (!read_size(reader, layout.height)) return false;
  if (!read_optional_size(reader, layout.min_width)) return false;
  if (!read_optional_size(reader, layout.min_height)) return false;
  if (!read_optional_size(reader, layout.max_width)) return false;
  if (!read_optional_size(reader, layout.max_height)) return false;

  const std::uint32_t constraint_count = reader.u32();
  if (reader.failed()) return false;
  if (static_cast<std::size_t>(constraint_count) > reader.remaining() / 8) {
    reader.fail("truncated", "constraint refs exceed the remaining payload");
    return false;
  }
  layout.constraints.reserve(constraint_count);
  for (std::uint32_t i = 0; i < constraint_count; ++i) {
    std::string constraint;
    if (!read_ref(reader, strings, constraint)) return false;
    layout.constraints.push_back(std::move(constraint));
  }
  return true;
}

bool read_style(Reader& reader, const Strings& strings, Style& style) {
  if (!read_ref(reader, strings, style.theme)) return false;

  const std::uint8_t bevel = reader.u8();
  if (reader.failed()) return false;
  if (bevel > 1) {
    reader.fail("bad_flag", "bevel flag must be 0 or 1");
    return false;
  }
  style.bevel = bevel != 0;

  if (!read_insets(reader, style.padding)) return false;
  if (!read_insets(reader, style.margin)) return false;

  const std::uint8_t has_slice = reader.u8();
  if (reader.failed()) return false;
  if (has_slice > 1) {
    reader.fail("bad_flag", "nine-slice flag must be 0 or 1");
    return false;
  }
  if (has_slice == 0) {
    style.nine_slice.reset();
    return true;
  }

  NineSlice slice;
  if (!read_ref(reader, strings, slice.image)) return false;
  slice.left = reader.i32();
  slice.top = reader.i32();
  slice.right = reader.i32();
  slice.bottom = reader.i32();
  if (reader.failed()) return false;
  style.nine_slice = std::move(slice);
  return true;
}

bool read_node(Reader& reader, const Strings& strings, Node& node, std::uint32_t& child_count) {
  if (!read_ref(reader, strings, node.id)) return false;

  const auto type = static_cast<NodeType>(reader.u8());
  if (reader.failed()) return false;
  if (static_cast<std::uint8_t>(type) > static_cast<std::uint8_t>(NodeType::ToastArea)) {
    reader.fail("bad_enum", "unknown node type");
    return false;
  }
  node.type = type;

  if (!read_layout(reader, strings, node.layout)) return false;
  if (!read_style(reader, strings, node.style)) return false;
  if (!read_ref(reader, strings, node.text)) return false;
  if (!read_ref(reader, strings, node.font)) return false;
  if (!read_ref(reader, strings, node.bind)) return false;
  if (!read_ref(reader, strings, node.bind_two_way)) return false;
  if (!read_ref(reader, strings, node.visible)) return false;
  if (!read_ref(reader, strings, node.list_source)) return false;

  node.columns = reader.i32();
  if (reader.failed()) return false;

  const std::uint32_t event_count = reader.u32();
  if (reader.failed()) return false;
  if (static_cast<std::size_t>(event_count) > reader.remaining() / 16) {
    reader.fail("truncated", "event refs exceed the remaining payload");
    return false;
  }
  node.events.reserve(event_count);
  for (std::uint32_t i = 0; i < event_count; ++i) {
    EventBinding event;
    if (!read_ref(reader, strings, event.event)) return false;
    if (!read_ref(reader, strings, event.handler)) return false;
    node.events.push_back(std::move(event));
  }

  child_count = reader.u32();
  return !reader.failed();
}

struct Frame {
  Node* node = nullptr;
  std::uint32_t remaining = 0;
  std::size_t depth = 0;
};

constexpr std::size_t kMaxNodeDepth = kMaxUiTreeDepth;

}  // namespace

BinaryDocument compile_document(const Node& root) {
  StringTable strings;
  const std::size_t node_count = collect_strings(root, strings);

  Writer writer;
  writer.raw(kMagic);
  writer.u16(kFormatVersion);
  writer.u32(static_cast<std::uint32_t>(node_count));
  writer.u32(static_cast<std::uint32_t>(strings.entries().size()));
  for (const std::string& entry : strings.entries()) {
    writer.u32(static_cast<std::uint32_t>(entry.size()));
    writer.raw(entry);
  }
  write_node(writer, strings, root);

  BinaryDocument document;
  document.bytes = writer.take();
  document.hash = fnv1a64(document.bytes);
  return document;
}

BinaryLoadResult load_document(std::span<const std::uint8_t> bytes) {
  BinaryLoadResult result;
  result.hash = fnv1a64(bytes);

  Reader reader(bytes);
  reader.set_string_budget(bytes.size() * 8);
  const std::string_view magic = reader.string(4);
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }
  if (magic != kMagic) {
    reader.fail("bad_magic", "expected the PKUI magic");
    result.error = reader.error();
    return result;
  }

  const std::uint16_t version = reader.u16();
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }
  if (version != kFormatVersion) {
    const std::string message = "expected UI binary version " +
                                std::to_string(kFormatVersion) + ", found " +
                                std::to_string(version);
    reader.fail("unsupported_version", message);
    result.error = reader.error();
    return result;
  }

  const std::uint32_t node_count = reader.u32();
  const std::uint32_t string_count = reader.u32();
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }
  if (node_count == 0) {
    reader.fail("bad_node_count", "document declares no nodes");
    result.error = reader.error();
    return result;
  }
  if (static_cast<std::size_t>(string_count) > reader.remaining() / 4) {
    reader.fail("truncated", "string table exceeds the remaining payload");
    result.error = reader.error();
    return result;
  }

  Strings strings;
  strings.reserve(string_count);
  for (std::uint32_t i = 0; i < string_count; ++i) {
    const std::uint32_t length = reader.u32();
    if (reader.failed()) break;
    strings.push_back(reader.string(length));
    if (reader.failed()) break;
  }
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }

  Node root;
  std::uint32_t child_count = 0;
  if (!read_node(reader, strings, root, child_count)) {
    result.error = reader.error();
    return result;
  }

  std::uint32_t decoded = 1;
  std::vector<Frame> stack;
  if (child_count != 0) stack.push_back(Frame{&root, child_count, 0});
  while (!stack.empty()) {
    Frame& frame = stack.back();
    if (frame.remaining == 0) {
      stack.pop_back();
      continue;
    }
    --frame.remaining;
    if (decoded >= node_count) {
      reader.fail("bad_node_count", "child counts exceed the declared node count");
      break;
    }
    const std::size_t child_depth = frame.depth + 1;
    if (child_depth > kMaxNodeDepth) {
      reader.fail("depth_limit", "node tree exceeds the nesting limit");
      break;
    }
    frame.node->children.emplace_back();
    Node* child = &frame.node->children.back();
    std::uint32_t grandchild_count = 0;
    if (!read_node(reader, strings, *child, grandchild_count)) break;
    ++decoded;
    if (grandchild_count != 0) stack.push_back(Frame{child, grandchild_count, child_depth});
  }
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }
  if (decoded != node_count) {
    reader.fail("bad_node_count", "node count does not match the tree");
    result.error = reader.error();
    return result;
  }
  if (reader.remaining() != 0) {
    reader.fail("trailing_bytes", "payload has bytes after the last node");
    result.error = reader.error();
    return result;
  }
  std::unordered_set<std::string> ids;
  std::vector<const Node*> pending{&root};
  while (!pending.empty()) {
    const Node* node = pending.back();
    pending.pop_back();
    if (node->id.empty()) {
      reader.fail("empty_id", "node id is empty");
      break;
    }
    if (!ids.insert(node->id).second) {
      reader.fail("duplicate_id", "node id is duplicated");
      break;
    }
    for (const Node& child : node->children) pending.push_back(&child);
  }
  if (reader.failed()) {
    result.error = reader.error();
    return result;
  }

  result.root = std::move(root);
  return result;
}

}  // namespace poko::studio
