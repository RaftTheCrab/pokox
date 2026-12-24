// LOC-01: the string catalog compiler. Asserts source order and form order for
// a valid catalog, one crafted input per rejection code with its key and
// one-based line, that any bad entry withholds the whole catalog, and that
// formatting selects one/other and substitutes placeholders.
#include "poko/studio/ui_strings.hpp"

#include <cstdio>
#include <string>
#include <utility>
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

void expect_error(const char* source, const char* code, const char* key, std::size_t line) {
  const CompileResult result = compile_catalog(source, "en");
  CHECK(!result.ok());
  CHECK(!result.catalog.has_value());
  CHECK(result.errors.size() == 1);
  if (result.errors.size() != 1) return;
  CHECK(result.errors[0].code == code);
  CHECK(result.errors[0].key == key);
  CHECK(result.errors[0].line == line);
}

StringCatalog compile_ok(const char* source) {
  const CompileResult result = compile_catalog(source, "en");
  CHECK(result.ok());
  CHECK(result.errors.empty());
  CHECK(result.catalog.has_value());
  if (!result.catalog) return StringCatalog{};
  return *result.catalog;
}

void test_valid_catalog() {
  const CompileResult result = compile_catalog(
      "hello = Hello {name}\n"
      "items = [one] {count} item | [other] {count} items\n",
      "en");
  CHECK(result.ok());
  CHECK(result.catalog.has_value());
  if (!result.catalog) return;
  const StringCatalog& catalog = *result.catalog;
  CHECK(catalog.locale == "en");
  CHECK(catalog.entries.size() == 2);
  if (catalog.entries.size() != 2) return;

  CHECK(catalog.entries[0].key == "hello");
  CHECK(catalog.entries[0].forms.size() == 1);
  if (catalog.entries[0].forms.size() == 1)
    CHECK((catalog.entries[0].forms[0] == StringForm{"other", "Hello {name}"}));

  CHECK(catalog.entries[1].key == "items");
  CHECK(catalog.entries[1].forms.size() == 2);
  if (catalog.entries[1].forms.size() == 2) {
    CHECK((catalog.entries[1].forms[0] == StringForm{"one", "{count} item"}));
    CHECK((catalog.entries[1].forms[1] == StringForm{"other", "{count} items"}));
  }

  CHECK(catalog.find("hello") == &catalog.entries[0]);
  CHECK(catalog.find("items") == &catalog.entries[1]);
  CHECK(catalog.find("nope") == nullptr);
}

void test_duplicate_key() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "a = third\n",
      "duplicate_key", "a", 3);
}

void test_empty_entry() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "empty =   \n",
      "empty_entry", "empty", 3);
  expect_error(
      "a = first\r\n"
      "\r\n"
      "= no key\r\n",
      "empty_entry", "", 3);
  expect_error(
      "a = first\n"
      "b = second\n"
      "no separator\n",
      "empty_entry", "", 3);
  expect_error("items = [one] | [other] items\n", "empty_entry", "items", 1);
}

void test_bad_category() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "items = [one] {count} item | [some] {count} items\n",
      "bad_category", "items", 3);
  expect_error("items = [one {count} item | [other] x\n", "bad_category", "items", 1);
  expect_error("items = {count} item | [other] {count} items\n", "bad_category", "items", 1);
  expect_error("items = [one] a | [one] b | [other] c\n", "bad_category", "items", 1);
}

void test_missing_other() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "items = [one] {count} item | [two] {count} items\n",
      "missing_other", "items", 3);
}

void test_placeholder_mismatch() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "items = [one] {count} item | [other] items\n",
      "placeholder_mismatch", "items", 3);
  expect_error("items = [one] {a} {b} | [other] {a}\n", "placeholder_mismatch", "items", 1);
}

void test_bad_placeholder() {
  expect_error(
      "a = first\n"
      "b = second\n"
      "hello = Hi {name\n",
      "bad_placeholder", "hello", 3);
  expect_error("hi = {}\n", "bad_placeholder", "hi", 1);
  expect_error("hi = {na{me}}\n", "bad_placeholder", "hi", 1);
  expect_error("hi = name}\n", "bad_placeholder", "hi", 1);
  expect_error("ok = fine\nhi = {}", "bad_placeholder", "hi", 2);
}

void test_no_partial_catalog() {
  const CompileResult result = compile_catalog(
      "good = Fine {name}\n"
      "bad = Hi {name\n"
      "later = Later\n",
      "en");
  CHECK(!result.ok());
  CHECK(!result.catalog.has_value());
  CHECK(result.errors.size() == 1);
  if (result.errors.size() == 1) {
    CHECK(result.errors[0].code == "bad_placeholder");
    CHECK(result.errors[0].key == "bad");
    CHECK(result.errors[0].line == 2);
  }

  const CompileResult many = compile_catalog(
      "a = {x\n"
      "b = fine\n"
      "c = [one] item\n",
      "en");
  CHECK(!many.ok());
  CHECK(!many.catalog.has_value());
  CHECK(many.errors.size() == 2);
  if (many.errors.size() == 2) {
    CHECK(many.errors[0].code == "bad_placeholder");
    CHECK(many.errors[0].key == "a");
    CHECK(many.errors[0].line == 1);
    CHECK(many.errors[1].code == "missing_other");
    CHECK(many.errors[1].key == "c");
    CHECK(many.errors[1].line == 3);
  }
}

void test_format() {
  const StringCatalog catalog = compile_ok(
      "hello = Hello {name}\n"
      "items = [one] {count} item | [other] {count} items\n");
  const std::vector<std::pair<std::string, std::string>> no_args;

  const FormatResult one = format_string(catalog, "items", 1, {{"count", "1"}});
  CHECK(one.ok());
  CHECK(one.code.empty());
  CHECK(one.text.has_value());
  if (one.text) CHECK(*one.text == "1 item");

  const FormatResult other = format_string(catalog, "items", 2, {{"count", "2"}});
  CHECK(other.ok());
  CHECK(other.text.has_value());
  if (other.text) CHECK(*other.text == "2 items");

  const FormatResult many = format_string(catalog, "items", 5, {{"count", "5"}});
  CHECK(many.ok());
  CHECK(many.text.has_value());
  if (many.text) CHECK(*many.text == "5 items");

  const FormatResult hello = format_string(catalog, "hello", 3, {{"name", "Ada"}});
  CHECK(hello.ok());
  CHECK(hello.text.has_value());
  if (hello.text) CHECK(*hello.text == "Hello Ada");

  const FormatResult missing = format_string(catalog, "hello", 0, no_args);
  CHECK(!missing.ok());
  CHECK(!missing.text.has_value());
  CHECK(missing.code == "missing_argument");

  const FormatResult unknown = format_string(catalog, "nope", 0, no_args);
  CHECK(!unknown.ok());
  CHECK(unknown.code == "unknown_key");
}

void test_category_selection() {
  const StringCatalog catalog = compile_ok(
      "counts = [zero] {count} nothing | [one] {count} one | [two] {count} two | "
      "[few] {count} few | [many] {count} many | [other] {count} some\n");

  const FormatResult zero = format_string(catalog, "counts", 0, {{"count", "0"}});
  CHECK(zero.ok() && zero.text.has_value() && *zero.text == "0 nothing");
  const FormatResult one = format_string(catalog, "counts", 1, {{"count", "1"}});
  CHECK(one.ok() && one.text.has_value() && *one.text == "1 one");
  const FormatResult two = format_string(catalog, "counts", 2, {{"count", "2"}});
  CHECK(two.ok() && two.text.has_value() && *two.text == "2 two");
  const FormatResult few = format_string(catalog, "counts", 5, {{"count", "5"}});
  CHECK(few.ok() && few.text.has_value() && *few.text == "5 few");
  const FormatResult many = format_string(catalog, "counts", 11, {{"count", "11"}});
  CHECK(many.ok() && many.text.has_value() && *many.text == "11 many");

  const StringCatalog plain = compile_ok("n = [zero] {count} none | [other] {count} many\n");
  const FormatResult fallback = format_string(plain, "n", 1, {{"count", "1"}});
  CHECK(fallback.ok() && fallback.text.has_value() && *fallback.text == "1 many");
  const FormatResult plain_zero = format_string(plain, "n", 0, {{"count", "0"}});
  CHECK(plain_zero.ok() && plain_zero.text.has_value() && *plain_zero.text == "0 none");
}

}  // namespace

int main() {
  test_valid_catalog();
  test_duplicate_key();
  test_empty_entry();
  test_bad_category();
  test_missing_other();
  test_placeholder_mismatch();
  test_bad_placeholder();
  test_no_partial_catalog();
  test_format();
  test_category_selection();
  if (failures != 0) {
    std::fprintf(stderr, "ui_strings_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_strings_test: all checks passed\n");
  return 0;
}
