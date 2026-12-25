// STU-01: coverage for the shared read-side JSON used by .ui.json and glTF.
#include "poko/foundation/json.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                            \
  do {                                                         \
    if (!(cond)) {                                             \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                              \
    }                                                          \
  } while (0)

bool parse(const std::string& text, poko::json::Value* out, std::string* error = nullptr) {
  std::string local_error;
  return poko::json::Parser(text.data(), text.size()).parse(out, error ? error : &local_error);
}

void object_preserves_order_and_types() {
  poko::json::Value value;
  CHECK(parse(R"({"b": true, "a": [1, 2.5, null, "s"]})", &value));
  CHECK(value.is(poko::json::Value::Type::Object));
  CHECK(value.members.size() == 2);
  CHECK(value.members[0].first == "b");
  CHECK(value.members[1].first == "a");
  const poko::json::Value* b = value.get("b");
  CHECK(b && b->is(poko::json::Value::Type::Bool) && b->boolean);
  const poko::json::Value* a = value.get("a");
  CHECK(a && a->is(poko::json::Value::Type::Array));
  CHECK(a->items.size() == 4);
  CHECK(a->items[0].is(poko::json::Value::Type::Number) && a->items[0].number == 1.0);
  CHECK(a->items[1].number == 2.5);
  CHECK(a->items[2].is(poko::json::Value::Type::Null));
  CHECK(a->items[3].is(poko::json::Value::Type::String) && a->items[3].text == "s");
  CHECK(value.get("missing") == nullptr);
}

void strings_decode_escapes_and_unicode() {
  poko::json::Value value;
  const std::string text = "\"\\u00e9 \\ud83d\\ude00 \\n\\t\\\"\\\\\"";
  CHECK(parse(text, &value));
  CHECK(value.is(poko::json::Value::Type::String));
  const std::string expected = "\xC3\xA9 \xF0\x9F\x98\x80 \n\t\"\\";
  CHECK(value.text == expected);
}

void numbers_parse() {
  poko::json::Value value;
  CHECK(parse("[-1.5e2, 0, 1e-3]", &value));
  CHECK(value.items.size() == 3);
  CHECK(value.items[0].number == -150.0);
  CHECK(value.items[1].number == 0.0);
  CHECK(value.items[2].number == 1e-3);
}

void malformed_documents_are_rejected() {
  poko::json::Value value;
  CHECK(!parse("\"\\ud800\"", &value));          // lone high surrogate
  CHECK(!parse("\"\\udc00\\ud800\"", &value));    // lone low surrogate
  CHECK(!parse("1 2", &value));                  // trailing bytes
  CHECK(!parse(std::string("\"a\001b\""), &value));  // raw control byte
  CHECK(!parse("1e999", &value));                // non-finite number
  CHECK(!parse(R"({"a":1,})", &value));          // trailing comma
  CHECK(!parse("\"abc", &value));                // unterminated string

  std::string deep(70, '[');
  deep += '0';
  deep.append(70, ']');
  CHECK(!parse(deep, &value));                   // nesting bounded at kMaxDepth
}

void non_object_get_is_safe() {
  poko::json::Value value;
  CHECK(parse("[1]", &value));
  CHECK(value.get("a") == nullptr);
}

}  // namespace

int main() {
  object_preserves_order_and_types();
  strings_decode_escapes_and_unicode();
  numbers_parse();
  malformed_documents_are_rejected();
  non_object_get_is_safe();
  if (failures != 0) {
    std::fprintf(stderr, "%d json check(s) failed\n", failures);
    return 1;
  }
  std::printf("json_test: all checks passed\n");
  return 0;
}
