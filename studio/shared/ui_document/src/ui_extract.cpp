#include "poko/studio/ui_extract.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {
namespace {

[[nodiscard]] bool is_segment_char(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '_';
}

struct KeyAttempt {
  enum class Status { ignored, valid, invalid };

  Status status = Status::ignored;
  std::string key;
  std::string detail;
};

[[nodiscard]] KeyAttempt parse_key(std::string_view value) {
  KeyAttempt attempt;
  if (value.empty() || value.front() != '@') return attempt;

  if (value.size() == 1 || !is_segment_char(value[1])) {
    attempt.status = KeyAttempt::Status::invalid;
    attempt.detail = value.size() > 1 && value[1] == '.'
                         ? "key has an empty segment"
                         : "bare '@' is not a key";
    return attempt;
  }

  std::size_t index = 1;
  for (;;) {
    const std::size_t segment_begin = index;
    while (index < value.size() && is_segment_char(value[index])) ++index;
    attempt.key.append(value.substr(segment_begin, index - segment_begin));
    if (index == value.size()) {
      attempt.status = KeyAttempt::Status::valid;
      return attempt;
    }
    if (value[index] != '.') {
      attempt.key.clear();
      return attempt;
    }
    if (index + 1 == value.size()) {
      attempt.status = KeyAttempt::Status::invalid;
      attempt.detail = "key ends with '.'";
      return attempt;
    }
    if (!is_segment_char(value[index + 1])) {
      attempt.status = KeyAttempt::Status::invalid;
      attempt.detail = "key has an empty segment";
      return attempt;
    }
    attempt.key.push_back('.');
    ++index;
  }
}

void add_document_field(std::string_view value, std::string_view node_id,
                        std::vector<std::string>& node_keys, ExtractResult& result) {
  const KeyAttempt attempt = parse_key(value);
  if (attempt.status == KeyAttempt::Status::ignored) return;
  if (attempt.status == KeyAttempt::Status::invalid) {
    result.errors.push_back(ExtractError{"invalid_key", attempt.detail, 0});
    return;
  }
  if (std::find(node_keys.begin(), node_keys.end(), attempt.key) != node_keys.end()) return;
  node_keys.push_back(attempt.key);
  result.hits.push_back(ExtractHit{attempt.key, std::string(node_id), "", 0, 0});
}

void visit_node(const Node& node, ExtractResult& result) {
  std::vector<std::string> node_keys;
  add_document_field(node.text, node.id, node_keys, result);
  add_document_field(node.bind, node.id, node_keys, result);
  add_document_field(node.visible, node.id, node_keys, result);
  for (const Node& child : node.children) visit_node(child, result);
}

struct Cursor {
  std::string_view source;
  std::size_t index = 0;
  std::size_t line = 1;
  std::size_t column = 1;

  [[nodiscard]] bool at_end() const { return index >= source.size(); }
  [[nodiscard]] bool has_next() const { return index + 1 < source.size(); }
  [[nodiscard]] char peek() const { return source[index]; }
  [[nodiscard]] char next() const { return source[index + 1]; }

  void step() {
    const unsigned char byte = static_cast<unsigned char>(source[index]);
    if (byte == '\n') {
      ++line;
      column = 1;
    } else {
      const bool next_is_continuation =
          has_next() && (static_cast<unsigned char>(source[index + 1]) & 0xC0) == 0x80;
      if (!next_is_continuation) ++column;
    }
    ++index;
  }
};

[[nodiscard]] bool scan_literal(Cursor& cursor, std::string_view path, ExtractResult& result) {
  const std::size_t literal_line = cursor.line;
  cursor.step();
  const std::size_t content_line = cursor.line;
  const std::size_t content_column = cursor.column;
  std::string content;
  std::size_t brace_depth = 0;
  bool terminated = false;

  while (!cursor.at_end()) {
    const char c = cursor.peek();
    if (c == '\n') break;
    if (c == '\\') {
      cursor.step();
      if (cursor.at_end() || cursor.peek() == '\n') break;
      content.push_back(cursor.peek());
      cursor.step();
      continue;
    }
    if (c == '"') {
      if (brace_depth == 0) {
        cursor.step();
        terminated = true;
        break;
      }
      if (!scan_literal(cursor, path, result)) return false;
      continue;
    }
    if (c == '{') {
      ++brace_depth;
      content.push_back(c);
      cursor.step();
      continue;
    }
    if (c == '}') {
      if (brace_depth > 0) --brace_depth;
      content.push_back(c);
      cursor.step();
      continue;
    }
    content.push_back(c);
    cursor.step();
  }

  if (!terminated) {
    result.errors.push_back(
        ExtractError{"unterminated_string", "unterminated string literal", literal_line});
    return false;
  }

  const KeyAttempt attempt = parse_key(content);
  if (attempt.status == KeyAttempt::Status::invalid) {
    result.errors.push_back(ExtractError{"invalid_key", attempt.detail, content_line});
  } else if (attempt.status == KeyAttempt::Status::valid) {
    result.hits.push_back(
        ExtractHit{attempt.key, "", std::string(path), content_line, content_column});
  }
  return true;
}

void skip_block_comment(Cursor& cursor, ExtractResult& result) {
  const std::size_t comment_line = cursor.line;
  cursor.step();
  cursor.step();
  while (!cursor.at_end()) {
    if (cursor.peek() == '*' && cursor.has_next() && cursor.next() == '/') {
      cursor.step();
      cursor.step();
      return;
    }
    cursor.step();
  }
  result.errors.push_back(
      ExtractError{"unterminated_comment", "unterminated block comment", comment_line});
}

}  // namespace

ExtractResult extract_document_keys(const Node& root) {
  ExtractResult result;
  visit_node(root, result);
  return result;
}

ExtractResult extract_mute_keys(std::string_view source, std::string_view path) {
  ExtractResult result;
  Cursor cursor;
  cursor.source = source;
  while (!cursor.at_end()) {
    const char c = cursor.peek();
    if (c == '/' && cursor.has_next() && cursor.next() == '/') {
      cursor.step();
      cursor.step();
      while (!cursor.at_end() && cursor.peek() != '\n') cursor.step();
      continue;
    }
    if (c == '/' && cursor.has_next() && cursor.next() == '*') {
      skip_block_comment(cursor, result);
      continue;
    }
    if (c == '"') {
      (void)scan_literal(cursor, path, result);
      continue;
    }
    cursor.step();
  }
  return result;
}

std::vector<std::string> unique_keys(const ExtractResult& result) {
  std::vector<std::string> keys;
  keys.reserve(result.hits.size());
  for (const ExtractHit& hit : result.hits) keys.push_back(hit.key);
  std::sort(keys.begin(), keys.end());
  keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
  return keys;
}

std::vector<std::string> missing_keys(const ExtractResult& result,
                                      const StringCatalog& catalog) {
  std::vector<std::string> missing = unique_keys(result);
  missing.erase(std::remove_if(missing.begin(), missing.end(),
                               [&catalog](const std::string& key) {
                                 return catalog.find(key) != nullptr;
                               }),
                missing.end());
  return missing;
}

}  // namespace poko::studio
