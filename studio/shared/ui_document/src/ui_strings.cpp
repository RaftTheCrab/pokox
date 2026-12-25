#include "poko/studio/ui_strings.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {
namespace {

constexpr std::string_view kPluralCategories[] = {"zero", "one", "two", "few", "many", "other"};

[[nodiscard]] bool is_space(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

[[nodiscard]] std::string_view trim(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && is_space(text[begin])) ++begin;
  while (end > begin && is_space(text[end - 1])) --end;
  return text.substr(begin, end - begin);
}

[[nodiscard]] bool is_plural_category(std::string_view name) {
  for (std::string_view category : kPluralCategories)
    if (category == name) return true;
  return false;
}

[[nodiscard]] CatalogError make_error(std::string_view code, std::string_view key,
                                      std::size_t line, std::string message) {
  return CatalogError{std::string(code), std::string(key), line, std::move(message)};
}

void sort_unique(std::vector<std::string>& names) {
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
}

// A placeholder name is a non-empty run of characters other than whitespace,
// braces and `|`; `|` is reserved so form splitting never looks inside braces.
[[nodiscard]] bool scan_placeholders(std::string_view text, std::vector<std::string>& names,
                                     std::string* detail) {
  names.clear();
  std::size_t i = 0;
  while (i < text.size()) {
    const char c = text[i];
    if (c == '}') {
      *detail = "unmatched '}'";
      return false;
    }
    if (c != '{') {
      ++i;
      continue;
    }
    const std::size_t close = text.find('}', i + 1);
    if (close == std::string_view::npos) {
      *detail = "unclosed '{'";
      return false;
    }
    const std::string_view name = text.substr(i + 1, close - i - 1);
    if (name.empty()) {
      *detail = "empty placeholder name";
      return false;
    }
    for (char c2 : name) {
      if (c2 == '{') {
        *detail = "nested '{'";
        return false;
      }
      if (is_space(c2) || c2 == '|') {
        *detail = "placeholder name contains whitespace or '|'";
        return false;
      }
    }
    names.emplace_back(name);
    i = close + 1;
  }
  return true;
}

struct ParsedValue {
  std::vector<StringForm> forms;
  std::string error_code;
  std::string error_message;
};

[[nodiscard]] ParsedValue parse_value(std::string_view value) {
  ParsedValue parsed;
  const bool plural = value.front() == '[' || value.find('|') != std::string_view::npos;
  if (!plural) {
    std::vector<std::string> names;
    std::string detail;
    if (!scan_placeholders(value, names, &detail)) {
      parsed.error_code = "bad_placeholder";
      parsed.error_message = std::move(detail);
      return parsed;
    }
    parsed.forms.push_back(StringForm{"other", std::string(value)});
    return parsed;
  }

  std::vector<std::vector<std::string>> placeholders;
  std::vector<std::string_view> seen_categories;
  std::size_t begin = 0;
  for (;;) {
    const std::size_t bar = value.find('|', begin);
    const std::size_t end = bar == std::string_view::npos ? value.size() : bar;
    const std::string_view segment = trim(value.substr(begin, end - begin));

    if (segment.empty() || segment.front() != '[') {
      parsed.error_code = "bad_category";
      parsed.error_message = "expected [category] before plural text";
      return parsed;
    }
    const std::size_t close = segment.find(']');
    if (close == std::string_view::npos) {
      parsed.error_code = "bad_category";
      parsed.error_message = "unclosed [category]";
      return parsed;
    }
    const std::string_view category = trim(segment.substr(1, close - 1));
    if (!is_plural_category(category)) {
      parsed.error_code = "bad_category";
      parsed.error_message = "unknown plural category '" + std::string(category) + "'";
      return parsed;
    }
    if (std::find(seen_categories.begin(), seen_categories.end(), category) !=
        seen_categories.end()) {
      parsed.error_code = "bad_category";
      parsed.error_message = "duplicate plural category '" + std::string(category) + "'";
      return parsed;
    }
    seen_categories.emplace_back(category);

    const std::string_view text = trim(segment.substr(close + 1));
    if (text.empty()) {
      parsed.error_code = "empty_entry";
      parsed.error_message = "plural form '" + std::string(category) + "' has no text";
      return parsed;
    }
    std::vector<std::string> names;
    std::string detail;
    if (!scan_placeholders(text, names, &detail)) {
      parsed.error_code = "bad_placeholder";
      parsed.error_message = std::move(detail);
      return parsed;
    }
    sort_unique(names);
    placeholders.push_back(std::move(names));
    parsed.forms.push_back(StringForm{std::string(category), std::string(text)});

    if (bar == std::string_view::npos) break;
    begin = bar + 1;
  }

  bool has_other = false;
  for (const StringForm& form : parsed.forms)
    if (form.category == "other") {
      has_other = true;
      break;
    }
  if (!has_other) {
    parsed.error_code = "missing_other";
    parsed.error_message = "plural entry has no 'other' form";
    return parsed;
  }

  for (std::size_t i = 1; i < placeholders.size(); ++i) {
    if (placeholders[i] != placeholders[0]) {
      parsed.error_code = "placeholder_mismatch";
      parsed.error_message =
          "plural form '" + parsed.forms[i].category + "' uses a different placeholder set";
      return parsed;
    }
  }
  return parsed;
}

[[nodiscard]] const StringForm* find_form(const StringEntry& entry, std::string_view category) {
  for (const StringForm& form : entry.forms)
    if (form.category == category) return &form;
  return nullptr;
}

[[nodiscard]] std::string_view category_for(std::int64_t magnitude) {
  if (magnitude == 0) return "zero";
  if (magnitude == 1) return "one";
  if (magnitude == 2) return "two";
  if (magnitude <= 10) return "few";
  return "many";
}

}  // namespace

const StringEntry* StringCatalog::find(std::string_view key) const {
  for (const StringEntry& entry : entries)
    if (entry.key == key) return &entry;
  return nullptr;
}

CompileResult compile_catalog(std::string_view source, std::string_view locale) {
  CompileResult result;
  StringCatalog catalog;
  catalog.locale = std::string(locale);
  std::vector<std::string_view> seen_keys;

  std::size_t line = 0;
  std::size_t position = 0;
  while (position < source.size()) {
    const std::size_t newline = source.find('\n', position);
    const std::string_view raw = newline == std::string_view::npos
                                     ? source.substr(position)
                                     : source.substr(position, newline - position);
    ++line;
    position = newline == std::string_view::npos ? source.size() : newline + 1;

    const std::string_view entry_line = trim(raw);
    if (entry_line.empty()) continue;

    const std::size_t equals = entry_line.find('=');
    if (equals == std::string_view::npos) {
      result.errors.push_back(
          make_error("empty_entry", "", line, "expected `key = text` on one line"));
      continue;
    }
    const std::string_view key = trim(entry_line.substr(0, equals));
    const std::string_view value = trim(entry_line.substr(equals + 1));
    if (key.empty()) {
      result.errors.push_back(make_error("empty_entry", "", line, "entry has no key"));
      continue;
    }
    if (std::find(seen_keys.begin(), seen_keys.end(), key) != seen_keys.end()) {
      result.errors.push_back(make_error("duplicate_key", key, line, "key is already defined"));
      continue;
    }
    seen_keys.emplace_back(key);
    if (value.empty()) {
      result.errors.push_back(make_error("empty_entry", key, line, "entry has no text"));
      continue;
    }

    ParsedValue parsed = parse_value(value);
    if (!parsed.error_code.empty()) {
      result.errors.push_back(
          make_error(parsed.error_code, key, line, std::move(parsed.error_message)));
      continue;
    }
    catalog.entries.push_back(StringEntry{std::string(key), std::move(parsed.forms)});
  }

  if (result.errors.empty()) result.catalog = std::move(catalog);
  return result;
}

FormatResult format_string(const StringCatalog& catalog, std::string_view key, std::int32_t count,
                           const std::vector<std::pair<std::string, std::string>>& args) {
  const StringEntry* entry = catalog.find(key);
  if (entry == nullptr) return FormatResult{std::nullopt, "unknown_key"};

  const std::int64_t magnitude =
      count < 0 ? -static_cast<std::int64_t>(count) : static_cast<std::int64_t>(count);
  std::string_view category = magnitude == 1 ? "one" : "other";
  if (magnitude != 1) {
    const std::string_view candidate = category_for(magnitude);
    if (candidate != "other" && find_form(*entry, candidate) != nullptr) category = candidate;
  }
  const StringForm* form = find_form(*entry, category);
  if (form == nullptr) form = find_form(*entry, "other");
  if (form == nullptr) return FormatResult{std::nullopt, "missing_form"};

  std::string text;
  text.reserve(form->text.size());
  const std::string_view pattern = form->text;
  std::size_t i = 0;
  while (i < pattern.size()) {
    const char c = pattern[i];
    if (c == '}') return FormatResult{std::nullopt, "bad_placeholder"};
    if (c != '{') {
      text.push_back(c);
      ++i;
      continue;
    }
    const std::size_t close = pattern.find('}', i + 1);
    if (close == std::string_view::npos) return FormatResult{std::nullopt, "bad_placeholder"};
    const std::string_view name = pattern.substr(i + 1, close - i - 1);
    if (name.empty() || name.find('{') != std::string_view::npos)
      return FormatResult{std::nullopt, "bad_placeholder"};

    const std::string* value = nullptr;
    for (const auto& [arg_name, arg_value] : args)
      if (arg_name == name) {
        value = &arg_value;
        break;
      }
    if (value == nullptr) return FormatResult{std::nullopt, "missing_argument"};
    text.append(*value);
    i = close + 1;
  }
  return FormatResult{std::move(text), ""};
}

}  // namespace poko::studio
