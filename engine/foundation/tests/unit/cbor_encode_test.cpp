// Spec 21: canonical CBOR encoder — shortest arguments, canonical map order,
// shortest float that round-trips, and deterministic output.
#include "poko/foundation/cbor.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using poko::cbor::Type;
using poko::cbor::Value;

Value make_uint(std::uint64_t raw) {
  Value value;
  value.type = Type::uint;
  value.u = raw;
  return value;
}

Value make_nint(std::int64_t raw) {
  Value value;
  value.type = Type::nint;
  value.i = raw;
  value.u = static_cast<std::uint64_t>(-(raw + 1));
  return value;
}

Value make_text(std::string_view text) {
  Value value;
  value.type = Type::text;
  value.string = std::string(text);
  return value;
}

Value make_bytes(std::string_view bytes) {
  Value value;
  value.type = Type::bytes;
  value.string = std::string(bytes);
  return value;
}

Value make_real(double raw) {
  Value value;
  value.type = Type::real;
  value.real = raw;
  return value;
}

Value make_array() {
  Value value;
  value.type = Type::array;
  return value;
}

Value make_map() {
  Value value;
  value.type = Type::map;
  return value;
}

Value make_bool(bool raw) {
  Value value;
  value.type = Type::boolean;
  value.boolean = raw;
  return value;
}

std::vector<std::uint8_t> encoded(const Value& value) {
  std::vector<std::uint8_t> out;
  CHECK(poko::cbor::encode(value, out) == poko::cbor::Error::none);
  return out;
}

bool equals(const std::vector<std::uint8_t>& actual, std::initializer_list<std::uint8_t> expected) {
  return actual == std::vector<std::uint8_t>(expected);
}

void test_integer_shortest_form() {
  CHECK(equals(encoded(make_uint(0)), {0x00}));
  CHECK(equals(encoded(make_uint(23)), {0x17}));
  CHECK(equals(encoded(make_uint(24)), {0x18, 0x18}));
  CHECK(equals(encoded(make_uint(255)), {0x18, 0xFF}));
  CHECK(equals(encoded(make_uint(256)), {0x19, 0x01, 0x00}));
  CHECK(equals(encoded(make_uint(65535)), {0x19, 0xFF, 0xFF}));
  CHECK(equals(encoded(make_uint(65536)), {0x1A, 0x00, 0x01, 0x00, 0x00}));
  CHECK(equals(encoded(make_uint(0x1'0000'0000ull)), {0x1B, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00}));

  CHECK(equals(encoded(make_nint(-1)), {0x20}));
  CHECK(equals(encoded(make_nint(-24)), {0x37}));
  CHECK(equals(encoded(make_nint(-25)), {0x38, 0x18}));
  CHECK(equals(encoded(make_nint(-256)), {0x38, 0xFF}));
  CHECK(equals(encoded(make_nint(-257)), {0x39, 0x01, 0x00}));
}

void test_strings_and_arrays() {
  CHECK(equals(encoded(make_text("")), {0x60}));
  CHECK(equals(encoded(make_text("a")), {0x61, 'a'}));
  CHECK(equals(encoded(make_text("\xE2\x82\xAC")), {0x63, 0xE2, 0x82, 0xAC}));
  CHECK(equals(encoded(make_bytes(std::string_view("\x00\x01", 2))), {0x42, 0x00, 0x01}));

  Value array = make_array();
  array.items.push_back(make_uint(1));
  array.items.push_back(make_uint(2));
  array.items.push_back(make_uint(3));
  CHECK(equals(encoded(array), {0x83, 0x01, 0x02, 0x03}));

  Value empty = make_array();
  CHECK(equals(encoded(empty), {0x80}));
}

void test_simple_values() {
  CHECK(equals(encoded(make_bool(true)), {0xF5}));
  CHECK(equals(encoded(make_bool(false)), {0xF4}));
  Value null;
  CHECK(equals(encoded(null), {0xF6}));
}

void test_canonical_map_order() {
  // Insertion order b, a; canonical order is by encoded key length then bytes.
  Value map = make_map();
  map.entries.emplace_back(make_text("b"), make_uint(1));
  map.entries.emplace_back(make_text("a"), make_uint(2));
  CHECK(equals(encoded(map), {0xA2, 0x61, 'a', 0x02, 0x61, 'b', 0x01}));

  // "ab" encodes to 3 bytes, "a" to 2, so "a" sorts first regardless of bytes.
  Value lengths = make_map();
  lengths.entries.emplace_back(make_text("ab"), make_uint(1));
  lengths.entries.emplace_back(make_text("a"), make_uint(2));
  CHECK(equals(encoded(lengths), {0xA2, 0x61, 'a', 0x02, 0x62, 'a', 'b', 0x01}));

  // Equal-length keys order bytewise.
  Value bytewise = make_map();
  bytewise.entries.emplace_back(make_text("aa"), make_uint(1));
  bytewise.entries.emplace_back(make_text("ab"), make_uint(2));
  CHECK(equals(encoded(bytewise), {0xA2, 0x62, 'a', 'a', 0x01, 0x62, 'a', 'b', 0x02}));
}

void test_shortest_float() {
  CHECK(equals(encoded(make_real(0.0)), {0xF9, 0x00, 0x00}));
  CHECK(equals(encoded(make_real(1.0)), {0xF9, 0x3C, 0x00}));
  CHECK(equals(encoded(make_real(1.5)), {0xF9, 0x3E, 0x00}));
  CHECK(equals(encoded(make_real(-2.5)), {0xF9, 0xC1, 0x00}));
  CHECK(equals(encoded(make_real(65504.0)), {0xF9, 0x7B, 0xFF}));            // half max
  CHECK(equals(encoded(make_real(131072.0)), {0xFA, 0x48, 0x00, 0x00, 0x00}));  // half overflow
  CHECK(equals(encoded(make_real(0.1)), {0xFB, 0x3F, 0xB9, 0x99, 0x99, 0x99, 0x99, 0x99, 0x9A}));
  CHECK(equals(encoded(make_real(std::numeric_limits<double>::infinity())), {0xF9, 0x7C, 0x00}));
  CHECK(equals(encoded(make_real(-std::numeric_limits<double>::infinity())), {0xF9, 0xFC, 0x00}));
  CHECK(equals(encoded(make_real(std::numeric_limits<double>::quiet_NaN())), {0xF9, 0x7E, 0x00}));
}

// Every encoding must decode back to the same tree, and re-encoding that tree
// must give the same bytes: load/save is a fixed point.
void test_round_trip_fixed_point() {
  Value root = make_map();
  root.entries.emplace_back(make_text("schemaWord"), make_text("WobblyMango"));
  root.entries.emplace_back(make_text("root"), make_uint(1));
  Value entities = make_array();
  Value entity = make_map();
  entity.entries.emplace_back(make_text("id"), make_uint(1));
  entity.entries.emplace_back(make_text("name"), make_text("floor"));
  Value position = make_array();
  position.items.push_back(make_real(0.5));
  position.items.push_back(make_real(-1.0));
  position.items.push_back(make_real(32768.0));
  entity.entries.emplace_back(make_text("position"), std::move(position));
  entities.items.push_back(std::move(entity));
  root.entries.emplace_back(make_text("entities"), std::move(entities));

  const std::vector<std::uint8_t> first = encoded(root);
  const poko::cbor::Result decoded = poko::cbor::decode(
      std::string_view(reinterpret_cast<const char*>(first.data()), first.size()));
  CHECK(decoded.error == poko::cbor::Error::none);
  std::vector<std::uint8_t> second;
  CHECK(poko::cbor::encode(decoded.value, second) == poko::cbor::Error::none);
  CHECK(first == second);
}

void test_failure_paths() {
  // Invalid UTF-8 text is rejected instead of producing an undecodable file.
  Value bad = make_text("\xFF\xFE");
  std::vector<std::uint8_t> out{0xAA};
  CHECK(poko::cbor::encode(bad, out) == poko::cbor::Error::invalid_utf8);
  CHECK(out == std::vector<std::uint8_t>{0xAA});  // nothing appended on failure

  // Nesting past the 32-level cap.
  Value deep = make_array();
  for (int i = 0; i < 40; ++i) {
    Value next = make_array();
    next.items.push_back(std::move(deep));
    deep = std::move(next);
  }
  std::vector<std::uint8_t> nested;
  CHECK(poko::cbor::encode(deep, nested) == poko::cbor::Error::too_deep);
  CHECK(nested.empty());

  // Success appends rather than replaces.
  std::vector<std::uint8_t> prefix{0x01};
  CHECK(poko::cbor::encode(make_uint(2), prefix) == poko::cbor::Error::none);
  CHECK(equals(prefix, {0x01, 0x02}));
}
}  // namespace

int main() {
  test_integer_shortest_form();
  test_strings_and_arrays();
  test_simple_values();
  test_canonical_map_order();
  test_shortest_float();
  test_round_trip_fixed_point();
  test_failure_paths();
  if (failures != 0) std::fprintf(stderr, "%d CBOR encoder check(s) failed\n", failures);
  return failures == 0 ? 0 : 1;
}
