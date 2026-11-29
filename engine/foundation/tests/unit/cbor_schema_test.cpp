#include "poko/foundation/cbor_schema.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <string_view>

namespace {

using poko::cbor::Member;
using poko::cbor::SchemaErrc;
using poko::cbor::SchemaMigration;
using poko::cbor::SchemaSpec;
using poko::cbor::Type;
using poko::cbor::Value;
using poko::cbor::VersionedLoadResult;
using poko::cbor::VersionedSaveResult;

Value make_text(std::string s) {
  Value v;
  v.type = Type::text;
  v.string = std::move(s);
  return v;
}

Value make_uint(std::uint64_t u) {
  Value v;
  v.type = Type::uint;
  v.u = u;
  return v;
}

bool migrate_v1_to_v2(Value& root) {
  for (auto& m : root.entries) {
    if (m.first.type == Type::text && m.first.string == "schemaWord") {
      m.second = make_text("CrispFalcon");
    }
  }
  root.entries.emplace_back(make_text("version"), make_uint(2));
  return true;
}

bool migrate_a_to_b(Value& root) {
  for (auto& m : root.entries) {
    if (m.first.type == Type::text && m.first.string == "schemaWord") {
      m.second = make_text("CycleB");
    }
  }
  return true;
}

bool migrate_b_to_a(Value& root) {
  for (auto& m : root.entries) {
    if (m.first.type == Type::text && m.first.string == "schemaWord") {
      m.second = make_text("CycleA");
    }
  }
  return true;
}

void test_unmigrated_schema_fails_explicitly() {
  Value doc;
  doc.type = Type::map;
  doc.entries.emplace_back(make_text("name"), make_text("hero_mat"));

  const VersionedSaveResult saved = save_versioned_cbor(doc, "UnknownWord");
  assert(!saved.error);

  SchemaSpec spec;
  spec.target_word = "CrispFalcon";
  spec.required_keys = {"name", "version"};

  const std::string_view sv(
      reinterpret_cast<const char*>(saved.bytes.data()), saved.bytes.size());
  const VersionedLoadResult loaded = load_versioned_cbor(sv, spec);
  assert(loaded.error);
  assert(loaded.error.code == SchemaErrc::unmigrated_schema);
}

void test_migration_required_and_unknown_warnings() {
  Value v1;
  v1.type = Type::map;
  v1.entries.emplace_back(make_text("name"), make_text("arena_mat"));
  v1.entries.emplace_back(make_text("extraHint"), make_uint(9));

  const VersionedSaveResult saved = save_versioned_cbor(v1, "DustyAcorn");
  assert(!saved.error);

  SchemaSpec spec;
  spec.target_word = "CrispFalcon";
  spec.required_keys = {"name", "version"};
  spec.migrations.push_back(
      SchemaMigration{"DustyAcorn", "CrispFalcon", &migrate_v1_to_v2});

  const std::string_view sv(
      reinterpret_cast<const char*>(saved.bytes.data()), saved.bytes.size());
  const VersionedLoadResult loaded = load_versioned_cbor(sv, spec);
  assert(!loaded.error);
  assert(loaded.migrations_applied == 1);
  assert(loaded.warnings.size() == 1);
  assert(loaded.warnings[0] == "extraHint");

  // Missing required field fails.
  Value bad;
  bad.type = Type::map;
  const VersionedSaveResult bad_saved = save_versioned_cbor(bad, "CrispFalcon");
  assert(!bad_saved.error);
  const std::string_view bad_sv(
      reinterpret_cast<const char*>(bad_saved.bytes.data()),
      bad_saved.bytes.size());
  const VersionedLoadResult bad_loaded = load_versioned_cbor(bad_sv, spec);
  assert(bad_loaded.error.code == SchemaErrc::missing_required_field);
}

void test_migration_loop_detected() {
  Value doc;
  doc.type = Type::map;
  const VersionedSaveResult saved = save_versioned_cbor(doc, "CycleA");
  assert(!saved.error);

  SchemaSpec spec;
  spec.target_word = "CrispFalcon";
  spec.migrations.push_back(
      SchemaMigration{"CycleA", "CycleB", &migrate_a_to_b});
  spec.migrations.push_back(
      SchemaMigration{"CycleB", "CycleA", &migrate_b_to_a});

  const std::string_view sv(
      reinterpret_cast<const char*>(saved.bytes.data()), saved.bytes.size());
  const VersionedLoadResult loaded = load_versioned_cbor(sv, spec);
  assert(loaded.error);
  assert(loaded.error.code == SchemaErrc::migration_loop);
}

}  // namespace

int main() {
  test_unmigrated_schema_fails_explicitly();
  test_migration_required_and_unknown_warnings();
  test_migration_loop_detected();
  std::cout << "cbor_schema_test: all checks passed\n";
  return 0;
}
