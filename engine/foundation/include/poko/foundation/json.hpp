#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace poko::json {

// Read-side JSON for authoring formats (.ui.json, glTF chunks). Documents are
// small and trusted to be well-formed when they arrive from a tool, but the
// reader still fails closed: control bytes, lone surrogates, non-finite
// numbers and trailing bytes are errors, and nesting is bounded.
inline constexpr int kMaxDepth = 64;

// Object members cannot be std::pair<std::string, Value>: pair is not one of
// the templates allowed an incomplete type argument, so naming it inside
// Value's own definition is ill-formed. Clang rejects it (the defaulted
// vector destructor instantiates is_destructible<pair<string, Value>> while
// Value is still incomplete); GCC accepts it by luck. Member is declared here
// and completed after Value, the same shape cbor.hpp uses. It keeps .first
// and .second so member access and structured bindings are unchanged.
struct Member;

struct Value {
  enum class Type { Null, Bool, Number, String, Array, Object };

  Type type = Type::Null;
  bool boolean = false;
  double number = 0.0;
  std::string text;
  std::vector<Value> items;     // Array
  std::vector<Member> members;  // Object, in document order

  [[nodiscard]] const Value* get(const char* key) const;
  [[nodiscard]] bool is(Type wanted) const noexcept { return type == wanted; }
};

struct Member {
  std::string first;
  Value second;

  Member() = default;
  Member(std::string key, Value value)
      : first(std::move(key)), second(std::move(value)) {}
};

class Parser {
 public:
  Parser(const char* data, std::size_t size) : p_(data), end_(data + size) {}

  [[nodiscard]] bool parse(Value* out, std::string* error);

 private:
  bool reject(const char* message);
  void skip_ws();
  bool consume(const char* literal);
  bool parse_value(Value* out, int depth);
  bool parse_object(Value* out, int depth);
  bool parse_array(Value* out, int depth);
  bool parse_string(std::string* out);
  bool read_hex4(std::uint32_t* out);
  static void append_code_point(std::string* out, std::uint32_t cp);
  bool append_utf8(std::string* out);
  bool parse_number(double* out);

  const char* p_;
  const char* end_;
  std::string message_;
};

}  // namespace poko::json
