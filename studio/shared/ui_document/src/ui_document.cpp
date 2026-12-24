#include "poko/studio/ui_document.hpp"

#include "poko/foundation/json.hpp"

#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <string>
#include <utility>

namespace poko::studio {
namespace {

using json::Value;

constexpr const char* kTypeNames[] = {
    "Panel",        "Label",         "Image",       "BevelButton", "GlossInput",   "Checkbox",
    "Radio",        "ComboBox",      "Slider",      "ProgressBar", "Scrollbar",    "ListView",
    "InventoryGrid","TabStrip",      "Tooltip",     "Dialog",      "WindowFrame",  "TitleBar",
    "RichText",     "TreeView",      "MenuBar",     "SplitPane",   "Carousel",     "ColorPicker",
    "FilePicker",   "Graph",         "VideoSurface","ToastArea",
};

constexpr const char* kAnchorNames[] = {
    "TopLeft", "Top", "TopRight", "Left", "Center", "Right", "BottomLeft", "Bottom", "BottomRight",
    "Stretch",
};

struct Context {
  UiDocResult* out = nullptr;
  std::vector<std::string> ids;
};

[[nodiscard]] bool fail(Context& ctx, UiDocErrorCode code, std::string path, std::string detail) {
  ctx.out->error = UiDocError{code, std::move(path), std::move(detail)};
  return false;
}

[[nodiscard]] bool is_integer(double value) {
  return std::isfinite(value) && std::floor(value) == value;
}

[[nodiscard]] std::string child_path(const std::string& path, const char* key) {
  return path + "." + key;
}

void warn_unknown(const Value& object, const std::string& path,
                  std::initializer_list<const char*> known, Context& ctx) {
  for (const auto& member : object.members) {
    bool accepted = false;
    for (const char* key : known)
      if (member.first == key) {
        accepted = true;
        break;
      }
    if (!accepted) ctx.out->warnings.push_back(path + "." + member.first + ": unknown key");
  }
}

// A size is a finite integer number of pixels (sign decided by the caller), a
// whole percentage 1..100, or "fill" where filling is meaningful.
[[nodiscard]] bool read_size(const Value& value, const std::string& path, bool allow_negative,
                             bool allow_fill, Context& ctx, Size* out) {
  if (value.is(Value::Type::Number)) {
    if (!is_integer(value.number)) return fail(ctx, UiDocErrorCode::invalid_size, path, "expected a whole number of pixels");
    const double minimum = allow_negative ? -2147483648.0 : 0.0;
    if (value.number < minimum || value.number > 2147483647.0)
      return fail(ctx, UiDocErrorCode::invalid_size, path, "pixel value out of range");
    out->kind = SizeKind::Fixed;
    out->px = static_cast<std::int32_t>(value.number);
    return true;
  }
  if (value.is(Value::Type::String)) {
    if (allow_fill && value.text == "fill") {
      out->kind = SizeKind::Fill;
      return true;
    }
    if (value.text.size() >= 2 && value.text.back() == '%') {
      std::int32_t percent = 0;
      for (std::size_t i = 0; i + 1 < value.text.size(); ++i) {
        const char c = value.text[i];
        if (c < '0' || c > '9')
          return fail(ctx, UiDocErrorCode::invalid_size, path, "expected an integer percentage like \"72%\"");
        percent = percent * 10 + (c - '0');
        if (percent > 100) return fail(ctx, UiDocErrorCode::invalid_size, path, "percentage out of range");
      }
      if (percent < 1) return fail(ctx, UiDocErrorCode::invalid_size, path, "percentage out of range");
      out->kind = SizeKind::Percent;
      out->percent = percent;
      return true;
    }
  }
  return fail(ctx, UiDocErrorCode::invalid_size, path,
              allow_fill ? "expected a pixel number, a \"NN%\" string or \"fill\""
                         : "expected a pixel number or a \"NN%\" string");
}

[[nodiscard]] bool read_insets(const Value& value, const std::string& path, Context& ctx,
                               EdgeInsets* out) {
  if (value.is(Value::Type::Number)) {
    if (!is_integer(value.number) || value.number < 0.0 || value.number > 2147483647.0)
      return fail(ctx, UiDocErrorCode::invalid_style, path, "expected a non-negative whole number of dp");
    out->left = out->top = out->right = out->bottom = static_cast<std::int32_t>(value.number);
    return true;
  }
  if (!value.is(Value::Type::Object))
    return fail(ctx, UiDocErrorCode::invalid_style, path, "expected a number or a {left,top,right,bottom} object");
  warn_unknown(value, path, {"left", "top", "right", "bottom"}, ctx);
  std::int32_t* edges[] = {&out->left, &out->top, &out->right, &out->bottom};
  const char* names[] = {"left", "top", "right", "bottom"};
  for (int i = 0; i < 4; ++i) {
    const Value* edge = value.get(names[i]);
    if (!edge) continue;  // omitted edges are zero, the JavaScript-free default
    if (!edge->is(Value::Type::Number) || !is_integer(edge->number) || edge->number < 0.0 ||
        edge->number > 2147483647.0)
      return fail(ctx, UiDocErrorCode::invalid_style, path + "." + names[i],
                  "expected a non-negative whole number of dp");
    *edges[i] = static_cast<std::int32_t>(edge->number);
  }
  return true;
}

[[nodiscard]] bool read_string(const Value& value, const std::string& path, Context& ctx,
                               std::string* out) {
  if (!value.is(Value::Type::String))
    return fail(ctx, UiDocErrorCode::invalid_property_type, path, "expected a string");
  *out = value.text;
  return true;
}

[[nodiscard]] bool read_layout(const Value& value, const std::string& path, Context& ctx,
                               Layout* out) {
  if (!value.is(Value::Type::Object))
    return fail(ctx, UiDocErrorCode::invalid_property_type, path, "expected an object");
  warn_unknown(value, path,
               {"anchor", "offset", "width", "height", "minWidth", "minHeight", "maxWidth",
                "maxHeight", "constraints"},
               ctx);

  if (const Value* anchor = value.get("anchor")) {
    if (!anchor->is(Value::Type::String))
      return fail(ctx, UiDocErrorCode::invalid_anchor, path + ".anchor", "expected an anchor name");
    bool matched = false;
    for (std::size_t i = 0; i < std::size(kAnchorNames); ++i)
      if (anchor->text == kAnchorNames[i]) {
        out->anchor = static_cast<Anchor>(i);
        matched = true;
        break;
      }
    if (!matched)
      return fail(ctx, UiDocErrorCode::invalid_anchor, path + ".anchor",
                  "unknown anchor \"" + anchor->text + "\"");
  }

  if (const Value* offset = value.get("offset")) {
    if (!offset->is(Value::Type::Object))
      return fail(ctx, UiDocErrorCode::invalid_property_type, path + ".offset", "expected an object");
    warn_unknown(*offset, path + ".offset", {"x", "y"}, ctx);
    if (const Value* x = offset->get("x"))
      if (!read_size(*x, path + ".offset.x", true, false, ctx, &out->offset.x)) return false;
    if (const Value* y = offset->get("y"))
      if (!read_size(*y, path + ".offset.y", true, false, ctx, &out->offset.y)) return false;
  }

  if (const Value* width = value.get("width"))
    if (!read_size(*width, path + ".width", false, true, ctx, &out->width)) return false;
  if (const Value* height = value.get("height"))
    if (!read_size(*height, path + ".height", false, true, ctx, &out->height)) return false;

  struct Clamp {
    const char* key;
    std::optional<Size>* slot;
  };
  const Clamp clamps[] = {
      {"minWidth", &out->min_width}, {"minHeight", &out->min_height},
      {"maxWidth", &out->max_width}, {"maxHeight", &out->max_height},
  };
  for (const auto& clamp : clamps) {
    if (const Value* v = value.get(clamp.key)) {
      Size size;
      if (!read_size(*v, path + "." + clamp.key, false, false, ctx, &size)) return false;
      *clamp.slot = size;
    }
  }

  if (const Value* constraints = value.get("constraints")) {
    if (!constraints->is(Value::Type::Array))
      return fail(ctx, UiDocErrorCode::invalid_property_type, path + ".constraints", "expected an array of strings");
    for (std::size_t i = 0; i < constraints->items.size(); ++i) {
      const Value& relation = constraints->items[i];
      if (!relation.is(Value::Type::String) || relation.text.empty())
        return fail(ctx, UiDocErrorCode::invalid_property_type,
                    path + ".constraints[" + std::to_string(i) + "]", "expected a non-empty relation string");
      out->constraints.push_back(relation.text);
    }
  }
  return true;
}

[[nodiscard]] bool read_style(const Value& value, const std::string& path, Context& ctx,
                              Style* out) {
  if (!value.is(Value::Type::Object))
    return fail(ctx, UiDocErrorCode::invalid_style, path, "expected an object");
  warn_unknown(value, path, {"theme", "bevel", "padding", "margin", "nineSlice"}, ctx);

  if (const Value* theme = value.get("theme"))
    if (!read_string(*theme, path + ".theme", ctx, &out->theme)) return false;
  if (const Value* bevel = value.get("bevel")) {
    if (!bevel->is(Value::Type::Bool))
      return fail(ctx, UiDocErrorCode::invalid_style, path + ".bevel", "expected true or false");
    out->bevel = bevel->boolean;
  }
  if (const Value* padding = value.get("padding"))
    if (!read_insets(*padding, path + ".padding", ctx, &out->padding)) return false;
  if (const Value* margin = value.get("margin"))
    if (!read_insets(*margin, path + ".margin", ctx, &out->margin)) return false;

  if (const Value* slice = value.get("nineSlice")) {
    if (!slice->is(Value::Type::Object))
      return fail(ctx, UiDocErrorCode::invalid_style, path + ".nineSlice", "expected an object");
    const std::string slice_path = path + ".nineSlice";
    warn_unknown(*slice, slice_path, {"image", "left", "top", "right", "bottom"}, ctx);
    NineSlice parsed;
    const Value* image = slice->get("image");
    if (!image || !image->is(Value::Type::String) || image->text.empty())
      return fail(ctx, UiDocErrorCode::invalid_style, slice_path + ".image", "expected a non-empty image path");
    parsed.image = image->text;
    std::int32_t* edges[] = {&parsed.left, &parsed.top, &parsed.right, &parsed.bottom};
    const char* names[] = {"left", "top", "right", "bottom"};
    for (int i = 0; i < 4; ++i) {
      const Value* edge = slice->get(names[i]);
      if (!edge) return fail(ctx, UiDocErrorCode::invalid_style, slice_path + "." + names[i], "missing 9-slice edge");
      if (!edge->is(Value::Type::Number) || !is_integer(edge->number) || edge->number < 0.0 ||
          edge->number > 2147483647.0)
        return fail(ctx, UiDocErrorCode::invalid_style, slice_path + "." + names[i],
                    "expected a non-negative whole number of pixels");
      *edges[i] = static_cast<std::int32_t>(edge->number);
    }
    out->nine_slice = std::move(parsed);
  }
  return true;
}

[[nodiscard]] bool read_events(const Value& value, const std::string& path, Context& ctx,
                               std::vector<EventBinding>* out) {
  if (!value.is(Value::Type::Object))
    return fail(ctx, UiDocErrorCode::invalid_events, path, "expected an object of event -> handler");
  for (const auto& member : value.members) {
    if (member.first.empty())
      return fail(ctx, UiDocErrorCode::invalid_events, path, "event name must not be empty");
    if (!member.second.is(Value::Type::String) || member.second.text.empty())
      return fail(ctx, UiDocErrorCode::invalid_events, path + "." + member.first,
                  "handler must be a non-empty string");
    out->push_back(EventBinding{member.first, member.second.text});
  }
  return true;
}

[[nodiscard]] bool parse_node(const Value& value, const std::string& path, Context& ctx,
                              Node* out) {
  if (!value.is(Value::Type::Object))
    return fail(ctx, UiDocErrorCode::invalid_property_type, path, "expected a node object");
  warn_unknown(value, path,
               {"id", "type", "layout", "style", "text", "font", "bind", "bindTwoWay", "visible",
                "listSource", "columns", "events", "children"},
               ctx);

  const Value* id = value.get("id");
  if (!id || !id->is(Value::Type::String) || id->text.empty())
    return fail(ctx, UiDocErrorCode::missing_id, path + ".id", "every node needs a non-empty id");
  for (const auto& taken : ctx.ids)
    if (taken == id->text)
      return fail(ctx, UiDocErrorCode::duplicate_id, path + ".id", "duplicate node id \"" + id->text + "\"");
  ctx.ids.push_back(id->text);
  out->id = id->text;

  const Value* type = value.get("type");
  if (!type || !type->is(Value::Type::String))
    return fail(ctx, UiDocErrorCode::unknown_type, path + ".type", "every node needs a type");
  const auto parsed_type = node_type_from_name(type->text);
  if (!parsed_type)
    return fail(ctx, UiDocErrorCode::unknown_type, path + ".type", "unknown node type \"" + type->text + "\"");
  out->type = *parsed_type;

  if (const Value* layout = value.get("layout"))
    if (!read_layout(*layout, path + ".layout", ctx, &out->layout)) return false;
  if (const Value* style = value.get("style"))
    if (!read_style(*style, path + ".style", ctx, &out->style)) return false;

  struct TextField {
    const char* key;
    std::string* slot;
  };
  const TextField text_fields[] = {
      {"text", &out->text},       {"font", &out->font},
      {"bind", &out->bind},       {"bindTwoWay", &out->bind_two_way},
      {"visible", &out->visible}, {"listSource", &out->list_source},
  };
  for (const auto& field : text_fields)
    if (const Value* v = value.get(field.key))
      if (!read_string(*v, path + "." + field.key, ctx, field.slot)) return false;

  if (const Value* columns = value.get("columns")) {
    if (!columns->is(Value::Type::Number) || !is_integer(columns->number) || columns->number < 0.0 ||
        columns->number > 4096.0)
      return fail(ctx, UiDocErrorCode::invalid_property_type, path + ".columns",
                  "expected a whole number of columns");
    out->columns = static_cast<std::int32_t>(columns->number);
  }

  if (const Value* events = value.get("events"))
    if (!read_events(*events, path + ".events", ctx, &out->events)) return false;

  if (const Value* children = value.get("children")) {
    if (!children->is(Value::Type::Array))
      return fail(ctx, UiDocErrorCode::invalid_property_type, path + ".children", "expected an array of nodes");
    for (std::size_t i = 0; i < children->items.size(); ++i) {
      Node child;
      if (!parse_node(children->items[i], path + ".children[" + std::to_string(i) + "]", ctx, &child))
        return false;
      out->children.push_back(std::move(child));
    }
  }
  return true;
}

}  // namespace

const char* node_type_name(NodeType type) {
  const auto index = static_cast<std::size_t>(type);
  return index < std::size(kTypeNames) ? kTypeNames[index] : "";
}

std::optional<NodeType> node_type_from_name(std::string_view name) {
  for (std::size_t i = 0; i < std::size(kTypeNames); ++i)
    if (name == kTypeNames[i]) return static_cast<NodeType>(i);
  return std::nullopt;
}

UiDocResult parse_ui_document(std::string_view text) {
  UiDocResult result;
  Value root;
  std::string json_error;
  if (!json::Parser(text.data(), text.size()).parse(&root, &json_error)) {
    result.error = UiDocError{UiDocErrorCode::invalid_json, "", std::move(json_error)};
    return result;
  }
  if (!root.is(Value::Type::Object)) {
    result.error = UiDocError{UiDocErrorCode::root_not_object, "root", "the document must be a node object"};
    return result;
  }
  Context ctx{&result, {}};
  if (!parse_node(root, "root", ctx, &result.document.root)) {
    result.document = UiDocument{};
    result.warnings.clear();
    return result;
  }
  return result;
}

}  // namespace poko::studio
