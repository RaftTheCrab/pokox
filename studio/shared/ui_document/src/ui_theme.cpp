#include "poko/studio/ui_theme.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace poko::studio {
namespace {

constexpr std::size_t kMaxReferenceDepth = 32;
constexpr std::size_t kMaxExpandedBytes = 1u << 20;

ResolveResult failure(std::string code, std::string message) {
  return ResolveResult{std::nullopt, std::move(code), std::move(message)};
}

ResolveResult expansion_failure(std::string_view name) {
  return failure("expansion_limit", "token '" + std::string(name) +
                                        "' expands beyond " +
                                        std::to_string(kMaxExpandedBytes) + " bytes");
}

std::string cycle_message(const std::vector<std::string_view>& path,
                          std::string_view repeated) {
  std::string message = "reference cycle: ";
  const auto first = std::find(path.begin(), path.end(), repeated);
  for (auto it = first; it != path.end(); ++it) {
    message.append(*it);
    message.append(" -> ");
  }
  message.append(repeated);
  return message;
}

class PathScope {
 public:
  PathScope(std::vector<std::string_view>& path, std::string_view name) : path_(path) {
    path_.push_back(name);
  }
  ~PathScope() { path_.pop_back(); }

  PathScope(const PathScope&) = delete;
  PathScope& operator=(const PathScope&) = delete;

 private:
  std::vector<std::string_view>& path_;
};

ResolveResult resolve_reference(const Theme& theme, std::string_view name,
                                std::string_view referenced_by, std::size_t depth,
                                std::vector<std::string_view>& path,
                                std::size_t& remaining) {
  const ThemeToken* token = theme.find(name);
  if (token == nullptr) {
    std::string message = "token '" + std::string(referenced_by) +
                          "' references unknown token '" + std::string(name) + "'";
    return failure("missing_reference", std::move(message));
  }
  if (std::find(path.begin(), path.end(), name) != path.end()) {
    return failure("reference_cycle", cycle_message(path, name));
  }
  if (depth > kMaxReferenceDepth) {
    return failure("depth_limit", "token '" + std::string(name) +
                                      "' exceeds the reference chain limit of " +
                                      std::to_string(kMaxReferenceDepth) + " hops");
  }

  PathScope scope(path, name);
  const std::string& value = token->value;
  std::string out;
  std::size_t pos = 0;
  while (pos < value.size()) {
    const std::size_t open = value.find('{', pos);
    const std::size_t stray_close = value.find('}', pos);
    if (stray_close < open) {
      return failure("malformed_reference",
                     "token '" + std::string(name) + "' has an unmatched '}'");
    }
    if (open == std::string::npos) {
      const std::size_t take = value.size() - pos;
      if (take > remaining) return expansion_failure(name);
      remaining -= take;
      out.append(value, pos, std::string::npos);
      break;
    }
    const std::size_t take = open - pos;
    if (take > remaining) return expansion_failure(name);
    remaining -= take;
    out.append(value, pos, take);
    const std::size_t close = value.find('}', open + 1);
    if (close == std::string::npos) {
      return failure("malformed_reference",
                     "token '" + std::string(name) + "' has an unclosed '{'");
    }
    const std::string_view ref(value.data() + open + 1, close - open - 1);
    if (ref.empty()) {
      return failure("malformed_reference",
                     "token '" + std::string(name) + "' has an empty reference");
    }
    if (remaining == 0) return expansion_failure(name);
    --remaining;
    const ResolveResult nested =
        resolve_reference(theme, ref, name, depth + 1, path, remaining);
    if (!nested.ok()) return nested;
    out.append(*nested.value);
    pos = close + 1;
  }
  return ResolveResult{std::move(out), "", ""};
}

std::optional<std::uint8_t> hex_byte(std::string_view text) {
  if (text.size() != 2) return std::nullopt;
  unsigned value = 0;
  for (const char c : text) {
    value <<= 4;
    if (c >= '0' && c <= '9') {
      value |= static_cast<unsigned>(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      value |= static_cast<unsigned>(c - 'a' + 10);
    } else if (c >= 'A' && c <= 'F') {
      value |= static_cast<unsigned>(c - 'A' + 10);
    } else {
      return std::nullopt;
    }
  }
  return static_cast<std::uint8_t>(value);
}

}  // namespace

const ThemeToken* Theme::find(std::string_view name) const {
  const auto it = std::find_if(tokens.begin(), tokens.end(), [name](const ThemeToken& token) {
    return std::string_view(token.name) == name;
  });
  return it == tokens.end() ? nullptr : &*it;
}

ResolveResult resolve_token(const Theme& theme, std::string_view name) {
  if (theme.find(name) == nullptr) {
    return failure("missing_token", "theme '" + theme.id + "' has no token '" +
                                        std::string(name) + "'");
  }
  std::vector<std::string_view> path;
  std::size_t remaining = kMaxExpandedBytes;
  return resolve_reference(theme, name, name, 0, path, remaining);
}

std::optional<Rgba> parse_hex_color(std::string_view text) {
  if (text.size() != 7 && text.size() != 9) return std::nullopt;
  if (text.front() != '#') return std::nullopt;

  const std::optional<std::uint8_t> r = hex_byte(text.substr(1, 2));
  const std::optional<std::uint8_t> g = hex_byte(text.substr(3, 2));
  const std::optional<std::uint8_t> b = hex_byte(text.substr(5, 2));
  if (!r || !g || !b) return std::nullopt;

  Rgba color{*r, *g, *b, 255};
  if (text.size() == 9) {
    const std::optional<std::uint8_t> a = hex_byte(text.substr(7, 2));
    if (!a) return std::nullopt;
    color.a = *a;
  }
  return color;
}

const Theme& classic_theme() {
  static const Theme theme{
      "classic",
      {
          {"color.window", TokenKind::Color, "#ECE9D8"},
          {"color.panel", TokenKind::Color, "#F6F3EA"},
          {"color.text", TokenKind::Color, "#121214"},
          {"color.text.disabled", TokenKind::Color, "#9A978C"},
          {"color.bevel.light", TokenKind::Color, "#FFFFFF"},
          {"color.bevel.dark", TokenKind::Color, "#808078"},
          {"color.accent", TokenKind::Color, "#316AC5"},
          {"color.accent.text", TokenKind::Color, "#FFFFFF"},
          {"color.focus", TokenKind::Color, "{color.accent}"},
          {"stroke.bevel", TokenKind::Number, "1"},
          {"space.s", TokenKind::Dimension, "4dp"},
          {"space.m", TokenKind::Dimension, "8dp"},
          {"space.l", TokenKind::Dimension, "16dp"},
          {"radius.panel", TokenKind::Dimension, "0dp"},
          {"font.ui", TokenKind::Font, "\"Segoe UI 9\""},
          {"font.ui.small", TokenKind::Font, "\"Segoe UI 8\""},
      },
  };
  return theme;
}

const Theme& flat_theme() {
  static const Theme theme{
      "flat",
      {
          {"color.window", TokenKind::Color, "#1E2024"},
          {"color.panel", TokenKind::Color, "#262A30"},
          {"color.text", TokenKind::Color, "#F0F2F5"},
          {"color.text.disabled", TokenKind::Color, "#7C828D"},
          {"color.bevel.light", TokenKind::Color, "#5A606C"},
          {"color.bevel.dark", TokenKind::Color, "#111316"},
          {"color.accent", TokenKind::Color, "#4C8EF5"},
          {"color.accent.text", TokenKind::Color, "#0B0F14"},
          {"color.focus", TokenKind::Color, "{color.accent}"},
          {"stroke.bevel", TokenKind::Number, "1"},
          {"space.s", TokenKind::Dimension, "4dp"},
          {"space.m", TokenKind::Dimension, "8dp"},
          {"space.l", TokenKind::Dimension, "16dp"},
          {"radius.panel", TokenKind::Dimension, "6dp"},
          {"font.ui", TokenKind::Font, "\"Segoe UI 9\""},
          {"font.ui.small", TokenKind::Font, "\"Segoe UI 8\""},
      },
  };
  return theme;
}

const Theme* theme_by_id(std::string_view id) {
  if (id == classic_theme().id) return &classic_theme();
  if (id == flat_theme().id) return &flat_theme();
  return nullptr;
}

}  // namespace poko::studio
