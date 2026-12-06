#include "poko/studio/ui_layout.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace poko::studio {
namespace {

enum class Edge : std::uint8_t { Left, Right, Top, Bottom, Width, Height };

struct State {
  LayoutResult result;
  std::unordered_map<const Node*, std::size_t> index;
  std::unordered_map<std::string, std::size_t> by_id;
  std::vector<std::size_t> depth;
};

struct Relation {
  std::size_t lhs = 0;
  Edge lhs_edge = Edge::Left;
  std::size_t rhs = 0;
  Edge rhs_edge = Edge::Left;
  double offset = 0.0;
  std::size_t declaration = 0;
  std::string path;  // owning node id + ".layout.constraints[i]"
};

bool fail(State& state, LayoutErrorCode code, std::string path, std::string detail) {
  state.result.error = LayoutError{code, std::move(path), std::move(detail)};
  return false;
}

LayoutEntry& entry(State& state, const Node& node) {
  return state.result.nodes[state.index.at(&node)];
}

constexpr std::size_t kMaxTreeDepth = kMaxUiTreeDepth;
constexpr std::size_t kMaxTreeNodes = 5000;

bool collect(State& state, const Node& node, std::size_t node_depth) {
  if (node_depth > kMaxTreeDepth)
    return fail(state, LayoutErrorCode::depth_limit, node.id,
                "node tree exceeds the nesting limit of 32");
  if (state.result.nodes.size() >= kMaxTreeNodes)
    return fail(state, LayoutErrorCode::node_limit, node.id,
                "node tree exceeds the limit of 5000 nodes");
  const std::size_t slot = state.result.nodes.size();
  if (!state.by_id.emplace(node.id, slot).second)
    return fail(state, LayoutErrorCode::duplicate_id, node.id,
                "duplicate node id \"" + node.id + "\"");
  state.index.emplace(&node, slot);
  state.result.nodes.push_back(LayoutEntry{&node, LayoutRect{}});
  state.depth.push_back(node_depth);
  for (const Node& child : node.children)
    if (!collect(state, child, node_depth + 1)) return false;
  return true;
}

double resolve(const Size& size, double basis) {
  switch (size.kind) {
    case SizeKind::Fill: return basis;
    case SizeKind::Percent: return basis * static_cast<double>(size.percent) / 100.0;
    case SizeKind::Fixed: break;
  }
  return static_cast<double>(size.px);
}

double resolve_offset(const Size& size, double basis) {
  if (size.kind == SizeKind::Percent)
    return basis * static_cast<double>(size.percent) / 100.0;
  return size.kind == SizeKind::Fill ? 0.0 : static_cast<double>(size.px);
}

double clamp_extent(double value, const std::optional<Size>& minimum,
                    const std::optional<Size>& maximum, double basis) {
  double lower = 0.0;
  if (minimum) lower = std::max(0.0, resolve(*minimum, basis));
  value = std::max(value, lower);  // min wins when min and max conflict
  if (maximum) value = std::min(value, std::max(lower, resolve(*maximum, basis)));
  return value;
}

LayoutRect place_child(const Node& node, const LayoutRect& parent) {
  const Layout& layout = node.layout;
  const EdgeInsets& margin = node.style.margin;
  const double avail_w = std::max(0.0, parent.w - margin.left - margin.right);
  const double avail_h = std::max(0.0, parent.h - margin.top - margin.bottom);
  const double base_x = parent.x + margin.left;
  const double base_y = parent.y + margin.top;
  const double offset_x = resolve_offset(layout.offset.x, avail_w);
  const double offset_y = resolve_offset(layout.offset.y, avail_h);

  double w = 0.0;
  double h = 0.0;
  if (layout.anchor == Anchor::Stretch) {
    w = avail_w;
    h = avail_h;
  } else {
    w = resolve(layout.width, avail_w);
    h = resolve(layout.height, avail_h);
  }
  w = clamp_extent(std::max(w, 0.0), layout.min_width, layout.max_width, avail_w);
  h = clamp_extent(std::max(h, 0.0), layout.min_height, layout.max_height, avail_h);

  double x = base_x + offset_x;
  switch (layout.anchor) {
    case Anchor::TopLeft:
    case Anchor::Left:
    case Anchor::BottomLeft:
      x = base_x + offset_x;
      break;
    case Anchor::Top:
    case Anchor::Center:
    case Anchor::Bottom:
      x = base_x + (avail_w - w) / 2.0 + offset_x;
      break;
    case Anchor::TopRight:
    case Anchor::Right:
    case Anchor::BottomRight:
      x = base_x + avail_w - w - offset_x;
      break;
    case Anchor::Stretch:
      x = base_x + offset_x;
      break;
  }

  double y = base_y + offset_y;
  switch (layout.anchor) {
    case Anchor::TopLeft:
    case Anchor::Top:
    case Anchor::TopRight:
      y = base_y + offset_y;
      break;
    case Anchor::Left:
    case Anchor::Center:
    case Anchor::Right:
      y = base_y + (avail_h - h) / 2.0 + offset_y;
      break;
    case Anchor::BottomLeft:
    case Anchor::Bottom:
    case Anchor::BottomRight:
      y = base_y + avail_h - h - offset_y;
      break;
    case Anchor::Stretch:
      y = base_y + offset_y;
      break;
  }
  return LayoutRect{x, y, w, h};
}

void lay_out(State& state, const Node& node, const LayoutRect& box) {
  entry(state, node).bounds = box;
  const EdgeInsets& padding = node.style.padding;
  const LayoutRect content{box.x + padding.left, box.y + padding.top,
                           std::max(0.0, box.w - padding.left - padding.right),
                           std::max(0.0, box.h - padding.top - padding.bottom)};
  const std::size_t count = node.children.size();
  if (node.type == NodeType::InventoryGrid && node.columns > 0 && count > 0) {
    const auto cols = static_cast<std::size_t>(node.columns);
    const std::size_t lanes = std::min(cols, count);
    const std::size_t rows = (count + lanes - 1) / lanes;
    const double cell = std::min(content.w / static_cast<double>(lanes),
                                 content.h / static_cast<double>(rows));
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t row = i / lanes;
      const std::size_t col = i % lanes;
      const LayoutRect cell_box{content.x + static_cast<double>(col) * cell,
                                content.y + static_cast<double>(row) * cell, cell, cell};
      lay_out(state, node.children[i], cell_box);
    }
    return;
  }
  if (node.type == NodeType::TabStrip && count > 0) {
    const double tab_w = content.w / static_cast<double>(count);
    for (std::size_t i = 0; i < count; ++i) {
      const LayoutRect tab_box{content.x + static_cast<double>(i) * tab_w, content.y, tab_w,
                               content.h};
      lay_out(state, node.children[i], tab_box);
    }
    return;
  }
  for (const Node& child : node.children) lay_out(state, child, place_child(child, content));
}

std::optional<Edge> edge_from(std::string_view name) {
  if (name == "left") return Edge::Left;
  if (name == "right") return Edge::Right;
  if (name == "top") return Edge::Top;
  if (name == "bottom") return Edge::Bottom;
  if (name == "width") return Edge::Width;
  if (name == "height") return Edge::Height;
  return std::nullopt;
}

bool split_edge(std::string_view token, std::string* id, Edge* edge) {
  const std::size_t dot = token.rfind('.');
  if (dot == std::string_view::npos || dot == 0 || dot + 1 == token.size()) return false;
  const auto parsed = edge_from(token.substr(dot + 1));
  if (!parsed) return false;
  *id = std::string(token.substr(0, dot));
  *edge = *parsed;
  return true;
}

std::vector<std::string_view> tokenize(std::string_view text) {
  std::vector<std::string_view> tokens;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    const std::size_t start = i;
    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    if (i > start) tokens.push_back(text.substr(start, i - start));
  }
  return tokens;
}

bool parse_integer(std::string_view token, std::int64_t* out) {
  if (token.empty()) return false;
  const char* first = token.data();
  const char* last = token.data() + token.size();
  const auto parsed = std::from_chars(first, last, *out);
  return parsed.ec == std::errc{} && parsed.ptr == last;
}

bool parse_relation(std::string_view text, std::string* lhs_id, Edge* lhs_edge,
                    std::string* rhs_id, Edge* rhs_edge, double* offset,
                    std::string* why) {
  const auto tokens = tokenize(text);
  if (tokens.size() < 3) {
    *why = "expected `<id>.<edge> == <id>.<edge> [+|- N]`";
    return false;
  }
  if (tokens[1] != "==") {
    *why = "only the == operator is supported";
    return false;
  }
  if (!split_edge(tokens[0], lhs_id, lhs_edge)) {
    *why = "bad left-hand edge reference";
    return false;
  }
  if (!split_edge(tokens[2], rhs_id, rhs_edge)) {
    *why = "bad right-hand edge reference";
    return false;
  }
  *offset = 0.0;
  if (tokens.size() == 4) {
    const std::string_view token = tokens[3];
    std::int64_t value = 0;
    if (token.size() < 2 || (token[0] != '+' && token[0] != '-') ||
        !parse_integer(token.substr(1), &value)) {
      *why = "expected `+ N` or `- N` after the right-hand edge";
      return false;
    }
    *offset = static_cast<double>(token[0] == '-' ? -value : value);
  } else if (tokens.size() == 5) {
    std::int64_t value = 0;
    if ((tokens[3] != "+" && tokens[3] != "-") || !parse_integer(tokens[4], &value)) {
      *why = "expected `+ N` or `- N` after the right-hand edge";
      return false;
    }
    *offset = static_cast<double>(tokens[3] == "-" ? -value : value);
  } else if (tokens.size() > 5) {
    *why = "unexpected trailing tokens";
    return false;
  }
  return true;
}

double edge_value(const LayoutRect& rect, Edge edge) {
  switch (edge) {
    case Edge::Left: return rect.x;
    case Edge::Right: return rect.x + rect.w;
    case Edge::Top: return rect.y;
    case Edge::Bottom: return rect.y + rect.h;
    case Edge::Width: return rect.w;
    case Edge::Height: return rect.h;
  }
  return 0.0;
}

void set_edge(LayoutRect* rect, Edge edge, double value) {
  switch (edge) {
    case Edge::Left: rect->x = value; break;
    case Edge::Right: rect->x = value - rect->w; break;
    case Edge::Top: rect->y = value; break;
    case Edge::Bottom: rect->y = value - rect->h; break;
    case Edge::Width: rect->w = std::max(0.0, value); break;
    case Edge::Height: rect->h = std::max(0.0, value); break;
  }
}

// Edges a write to `edge` can move; used to keep relation order honest.
bool writes(Edge written, Edge read) {
  switch (written) {
    case Edge::Left:
    case Edge::Right: return read == Edge::Left || read == Edge::Right;
    case Edge::Top:
    case Edge::Bottom: return read == Edge::Top || read == Edge::Bottom;
    case Edge::Width: return read == Edge::Width || read == Edge::Right;
    case Edge::Height: return read == Edge::Height || read == Edge::Bottom;
  }
  return false;
}

bool solve_constraints(State& state) {
  std::vector<Relation> relations;
  for (std::size_t slot = 0; slot < state.result.nodes.size(); ++slot) {
    const Node& node = *state.result.nodes[slot].node;
    for (std::size_t i = 0; i < node.layout.constraints.size(); ++i) {
      Relation relation;
      std::string lhs_id;
      std::string rhs_id;
      std::string why;
      relation.path =
          node.id + ".layout.constraints[" + std::to_string(i) + "]";
      if (!parse_relation(node.layout.constraints[i], &lhs_id, &relation.lhs_edge,
                          &rhs_id, &relation.rhs_edge, &relation.offset, &why)) {
        return fail(state, LayoutErrorCode::malformed_constraint, relation.path,
                    why + ": \"" + node.layout.constraints[i] + "\"");
      }
      const auto lhs = state.by_id.find(lhs_id);
      const auto rhs = state.by_id.find(rhs_id);
      if (lhs == state.by_id.end() || rhs == state.by_id.end()) {
        return fail(state, LayoutErrorCode::unknown_node, relation.path,
                    "unknown node \"" + (lhs == state.by_id.end() ? lhs_id : rhs_id) +
                        "\"");
      }
      relation.lhs = lhs->second;
      relation.rhs = rhs->second;
      relation.declaration = relations.size();
      relations.push_back(std::move(relation));
    }
  }
  if (relations.empty()) return true;

  // A relation depends on every relation that writes an edge it reads, and
  // on earlier relations that write the same left-hand edge (last one wins).
  const std::size_t count = relations.size();
  std::vector<std::vector<std::size_t>> dependents(count);
  std::vector<std::size_t> indegree(count, 0);
  for (std::size_t i = 0; i < count; ++i) {
    for (std::size_t j = 0; j < count; ++j) {
      if (j == i) continue;
      const bool writes_rhs = writes(relations[j].lhs_edge, relations[i].rhs_edge) &&
                              relations[j].lhs == relations[i].rhs;
      const bool same_lhs = j < i && relations[j].lhs == relations[i].lhs &&
                            relations[j].lhs_edge == relations[i].lhs_edge;
      if (!writes_rhs && !same_lhs) continue;
      dependents[j].push_back(i);
      ++indegree[i];
    }
  }

  const auto shallower_first = [&](std::size_t a, std::size_t b) {
    const std::size_t depth_a = state.depth[relations[a].lhs];
    const std::size_t depth_b = state.depth[relations[b].lhs];
    if (depth_a != depth_b) return depth_a > depth_b;  // min-heap
    return relations[a].declaration > relations[b].declaration;
  };
  std::priority_queue<std::size_t, std::vector<std::size_t>, decltype(shallower_first)>
      ready(shallower_first);
  for (std::size_t i = 0; i < count; ++i)
    if (indegree[i] == 0) ready.push(i);

  std::size_t processed = 0;
  while (!ready.empty()) {
    const std::size_t i = ready.top();
    ready.pop();
    ++processed;
    const Relation& relation = relations[i];
    const Node& node = *state.result.nodes[relation.lhs].node;
    LayoutRect& rect = entry(state, node).bounds;
    const double value =
        edge_value(entry(state, *state.result.nodes[relation.rhs].node).bounds,
                   relation.rhs_edge) +
        relation.offset;
    set_edge(&rect, relation.lhs_edge, value);
    lay_out(state, node, rect);  // children follow the adjusted box
    for (const std::size_t dependent : dependents[i])
      if (--indegree[dependent] == 0) ready.push(dependent);
  }

  if (processed != count) {
    std::size_t first = count;
    for (std::size_t i = 0; i < count; ++i)
      if (indegree[i] != 0 &&
          (first == count ||
           shallower_first(i, first)))  // shallower_first is a min-heap compare
        first = i;
    return fail(state, LayoutErrorCode::circular_constraint, relations[first].path,
                "constraints depend on each other");
  }
  return true;
}

}  // namespace

const LayoutRect* LayoutResult::bounds_of(std::string_view id) const {
  for (const LayoutEntry& entry : nodes)
    if (entry.node->id == id) return &entry.bounds;
  return nullptr;
}

LayoutResult solve_layout(const Node& root, LayoutRect viewport) {
  State state;
  if (!collect(state, root, 0)) return std::move(state.result);
  lay_out(state, root, viewport);
  if (!solve_constraints(state)) return std::move(state.result);
  return std::move(state.result);
}

}  // namespace poko::studio
