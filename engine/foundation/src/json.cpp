#include "poko/foundation/json.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <limits>

namespace poko::json {

const Value* Value::get(const char* key) const {
  if (type != Type::Object) return nullptr;
  for (const auto& m : members)
    if (m.first == key) return &m.second;
  return nullptr;
}

bool Parser::parse(Value* out, std::string* error) {
  if (!parse_value(out, 0)) {
    if (error) *error = message_;
    return false;
  }
  skip_ws();
  if (p_ != end_) {
    if (error) *error = "trailing bytes after JSON value";
    return false;
  }
  return true;
}

bool Parser::reject(const char* message) {
  if (message_.empty()) message_ = message;
  return false;
}

void Parser::skip_ws() {
  while (p_ != end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
}

bool Parser::consume(const char* literal) {
  const std::size_t n = std::strlen(literal);
  if (static_cast<std::size_t>(end_ - p_) < n) return false;
  if (std::memcmp(p_, literal, n) != 0) return false;
  p_ += n;
  return true;
}

bool Parser::parse_value(Value* out, int depth) {
  if (depth > kMaxDepth) return reject("JSON nesting too deep");
  skip_ws();
  if (p_ == end_) return reject("unexpected end of JSON");
  switch (*p_) {
    case '{': return parse_object(out, depth);
    case '[': return parse_array(out, depth);
    case '"':
      out->type = Value::Type::String;
      return parse_string(&out->text);
    case 't':
      if (!consume("true")) return reject("bad JSON literal");
      out->type = Value::Type::Bool;
      out->boolean = true;
      return true;
    case 'f':
      if (!consume("false")) return reject("bad JSON literal");
      out->type = Value::Type::Bool;
      out->boolean = false;
      return true;
    case 'n':
      if (!consume("null")) return reject("bad JSON literal");
      out->type = Value::Type::Null;
      return true;
    default:
      out->type = Value::Type::Number;
      return parse_number(&out->number);
  }
}

bool Parser::parse_object(Value* out, int depth) {
  out->type = Value::Type::Object;
  ++p_;  // '{'
  skip_ws();
  if (p_ != end_ && *p_ == '}') {
    ++p_;
    return true;
  }
  for (;;) {
    skip_ws();
    if (p_ == end_ || *p_ != '"') return reject("object key must be a string");
    std::string key;
    if (!parse_string(&key)) return false;
    skip_ws();
    if (p_ == end_ || *p_ != ':') return reject("expected ':' after object key");
    ++p_;
    Value value;
    if (!parse_value(&value, depth + 1)) return false;
    out->members.emplace_back(std::move(key), std::move(value));
    skip_ws();
    if (p_ == end_) return reject("unterminated object");
    if (*p_ == ',') {
      ++p_;
      continue;
    }
    if (*p_ == '}') {
      ++p_;
      return true;
    }
    return reject("expected ',' or '}' in object");
  }
}

bool Parser::parse_array(Value* out, int depth) {
  out->type = Value::Type::Array;
  ++p_;  // '['
  skip_ws();
  if (p_ != end_ && *p_ == ']') {
    ++p_;
    return true;
  }
  for (;;) {
    Value value;
    if (!parse_value(&value, depth + 1)) return false;
    out->items.push_back(std::move(value));
    skip_ws();
    if (p_ == end_) return reject("unterminated array");
    if (*p_ == ',') {
      ++p_;
      continue;
    }
    if (*p_ == ']') {
      ++p_;
      return true;
    }
    return reject("expected ',' or ']' in array");
  }
}

bool Parser::parse_string(std::string* out) {
  out->clear();
  if (p_ == end_ || *p_ != '"') return reject("expected string");
  ++p_;
  while (p_ != end_) {
    const unsigned char c = static_cast<unsigned char>(*p_);
    if (c == '"') {
      ++p_;
      return true;
    }
    if (c < 0x20) return reject("control byte in JSON string");
    if (c != '\\') {
      out->push_back(static_cast<char>(c));
      ++p_;
      continue;
    }
    ++p_;
    if (p_ == end_) return reject("truncated escape in JSON string");
    const char esc = *p_++;
    switch (esc) {
      case '"': out->push_back('"'); break;
      case '\\': out->push_back('\\'); break;
      case '/': out->push_back('/'); break;
      case 'b': out->push_back('\b'); break;
      case 'f': out->push_back('\f'); break;
      case 'n': out->push_back('\n'); break;
      case 'r': out->push_back('\r'); break;
      case 't': out->push_back('\t'); break;
      case 'u': {
        if (!append_utf8(out)) return reject("bad \\u escape in JSON string");
        break;
      }
      default: return reject("unknown escape in JSON string");
    }
  }
  return reject("unterminated JSON string");
}

bool Parser::read_hex4(std::uint32_t* out) {
  if (end_ - p_ < 4) return false;
  std::uint32_t value = 0;
  for (int i = 0; i < 4; ++i) {
    const char c = *p_++;
    std::uint32_t digit;
    if (c >= '0' && c <= '9') digit = static_cast<std::uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f') digit = static_cast<std::uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') digit = static_cast<std::uint32_t>(c - 'A' + 10);
    else return false;
    value = (value << 4) | digit;
  }
  *out = value;
  return true;
}

void Parser::append_code_point(std::string* out, std::uint32_t cp) {
  if (cp < 0x80) {
    out->push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

bool Parser::append_utf8(std::string* out) {
  std::uint32_t cp = 0;
  if (!read_hex4(&cp)) return false;
  if (cp >= 0xD800 && cp <= 0xDBFF) {
    if (end_ - p_ < 6 || p_[0] != '\\' || p_[1] != 'u') return false;
    p_ += 2;
    std::uint32_t low = 0;
    if (!read_hex4(&low) || low < 0xDC00 || low > 0xDFFF) return false;
    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
  } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
    return false;  // lone low surrogate
  }
  append_code_point(out, cp);
  return true;
}

bool Parser::parse_number(double* out) {
  const char* start = p_;
  if (p_ != end_ && (*p_ == '-' || *p_ == '+')) ++p_;
  bool any = false;
  while (p_ != end_ && ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' ||
                        *p_ == '+' || *p_ == '-')) {
    ++p_;
    any = true;
  }
  if (!any) return reject("bad JSON number");
  const std::string token(start, p_);
  char* parsed_end = nullptr;
  const double value = std::strtod(token.c_str(), &parsed_end);
  if (!parsed_end || *parsed_end != '\0') return reject("bad JSON number");
  if (!std::isfinite(value)) return reject("non-finite JSON number");
  *out = value;
  return true;
}

}  // namespace poko::json
