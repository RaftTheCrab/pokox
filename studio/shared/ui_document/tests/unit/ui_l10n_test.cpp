// LOC-03: runtime resolver and fallback. Asserts that a key in both catalogs
// resolves to the locale text, that a key absent from the locale falls back to
// the base text with via "base", that an unknown key reports missing_key with
// no text, that "ar-EG" falls back to an "ar" bundle, that switching to an
// unavailable locale keeps the current one, that coverage reports the share of
// base keys the locale defines, and that plural selection still picks
// one/other. Also asserts that a missing argument surfaces the formatter's
// error, that a tag in the base's language family resolves to base, that
// locale-only keys are not counted in coverage, that an empty base reports 1.0,
// and that a duplicate locale tag keeps the first bundle.
#include "poko/studio/ui_l10n.hpp"

#include <cmath>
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

constexpr std::string_view kBaseSource =
    "greeting = Hello\n"
    "farewell = Goodbye\n"
    "items = [one] {count} item | [other] {count} items\n";

constexpr std::string_view kArEgSource =
    "greeting = Hello from ar-EG\n"
    "items = [one] {count} ar-EG item | [other] {count} ar-EG items\n";

constexpr std::string_view kArSource =
    "greeting = Hello from ar\n"
    "farewell = Goodbye from ar\n"
    "items = [one] {count} ar item | [other] {count} ar items\n";

constexpr std::string_view kArEgDuplicateSource =
    "greeting = Hello from duplicate\n";

constexpr std::string_view kFourKeyBaseSource =
    "greeting = Hello\n"
    "farewell = Goodbye\n"
    "items = [one] {count} item | [other] {count} items\n"
    "account = Account\n";

constexpr std::string_view kSparseSource =
    "greeting = Hello from sparse\n"
    "items = [one] {count} sparse item | [other] {count} sparse items\n"
    "extra = Extra locale text\n";

StringCatalog make_catalog(std::string_view source, std::string_view locale) {
  const CompileResult result = compile_catalog(source, locale);
  CHECK(result.ok());
  if (!result.catalog.has_value()) return StringCatalog{};
  return *result.catalog;
}

LocaleBundle make_bundle(std::string locale, std::string_view source) {
  StringCatalog catalog = make_catalog(source, locale);
  return LocaleBundle{std::move(locale), std::move(catalog)};
}

Localizer make_locale_localizer() {
  std::vector<LocaleBundle> locales;
  locales.push_back(make_bundle("ar-EG", kArEgSource));
  return Localizer(make_bundle("en", kBaseSource), std::move(locales));
}

Localizer make_language_localizer() {
  std::vector<LocaleBundle> locales;
  locales.push_back(make_bundle("ar", kArSource));
  return Localizer(make_bundle("en", kBaseSource), std::move(locales));
}

Localizer make_mixed_localizer() {
  std::vector<LocaleBundle> locales;
  locales.push_back(make_bundle("ar-EG", kArEgSource));
  locales.push_back(make_bundle("ar", kArSource));
  return Localizer(make_bundle("en", kBaseSource), std::move(locales));
}

void test_locale_wins_and_base_fallback() {
  Localizer localizer = make_locale_localizer();
  CHECK(localizer.locale() == "en");

  const ResolvedText base = localizer.resolve("greeting");
  CHECK(base.ok());
  CHECK(base.via == "base");
  CHECK(base.text.has_value() && *base.text == "Hello");

  localizer.set_locale("ar-EG");
  CHECK(localizer.locale() == "ar-EG");

  const ResolvedText translated = localizer.resolve("greeting");
  CHECK(translated.ok());
  CHECK(translated.code.empty());
  CHECK(translated.via == "ar-EG");
  CHECK(translated.text.has_value() && *translated.text == "Hello from ar-EG");

  const ResolvedText fallback = localizer.resolve("farewell");
  CHECK(fallback.ok());
  CHECK(fallback.via == "base");
  CHECK(fallback.text.has_value() && *fallback.text == "Goodbye");
}

void test_missing_key() {
  Localizer localizer = make_locale_localizer();
  localizer.set_locale("ar-EG");
  const ResolvedText missing = localizer.resolve("absent");
  CHECK(!missing.ok());
  CHECK(!missing.text.has_value());
  CHECK(missing.code == "missing_key");
  CHECK(missing.via == "none");
}

void test_missing_argument_reports_formatter_error() {
  Localizer localizer = make_locale_localizer();
  localizer.set_locale("ar-EG");

  const ResolvedText missing_arg = localizer.resolve("items", 1, {});
  CHECK(!missing_arg.ok());
  CHECK(!missing_arg.text.has_value());
  CHECK(missing_arg.code == "missing_argument");
  CHECK(missing_arg.via == "ar-EG");
}

void test_coverage() {
  Localizer localizer = make_locale_localizer();
  CHECK(std::abs(localizer.coverage() - 1.0) < 1e-12);
  localizer.set_locale("ar-EG");
  CHECK(std::abs(localizer.coverage() - 2.0 / 3.0) < 1e-12);
}

void test_coverage_ignores_locale_only_keys() {
  std::vector<LocaleBundle> locales;
  locales.push_back(make_bundle("ar-EG", kSparseSource));
  Localizer localizer(make_bundle("en", kFourKeyBaseSource), std::move(locales));
  localizer.set_locale("ar-EG");

  CHECK(std::abs(localizer.coverage() - 2.0 / 4.0) < 1e-12);

  const ResolvedText extra = localizer.resolve("extra");
  CHECK(extra.ok());
  CHECK(extra.via == "ar-EG");
  CHECK(extra.text.has_value() && *extra.text == "Extra locale text");
}

void test_empty_base_coverage() {
  Localizer localizer(LocaleBundle{"en", StringCatalog{}});
  CHECK(localizer.locale() == "en");
  CHECK(localizer.coverage() == 1.0);

  const ResolvedText missing = localizer.resolve("greeting");
  CHECK(missing.code == "missing_key");
  CHECK(missing.via == "none");
}

void test_plural_selection() {
  Localizer localizer = make_locale_localizer();
  localizer.set_locale("ar-EG");

  const ResolvedText one = localizer.resolve("items", 1, {{"count", "1"}});
  CHECK(one.ok());
  CHECK(one.via == "ar-EG");
  CHECK(one.text.has_value() && *one.text == "1 ar-EG item");

  const ResolvedText other = localizer.resolve("items", 7, {{"count", "7"}});
  CHECK(other.ok());
  CHECK(other.text.has_value() && *other.text == "7 ar-EG items");
}

void test_language_fallback() {
  Localizer localizer = make_language_localizer();
  localizer.set_locale("ar_eg");
  CHECK(localizer.locale() == "ar-EG");

  const ResolvedText greeting = localizer.resolve("greeting");
  CHECK(greeting.ok());
  CHECK(greeting.via == "ar");
  CHECK(greeting.text.has_value() && *greeting.text == "Hello from ar");
}

void test_base_language_family() {
  Localizer localizer = make_locale_localizer();
  localizer.set_locale("ar-EG");

  localizer.set_locale("en-US");
  CHECK(localizer.locale() == "en-US");
  const ResolvedText us = localizer.resolve("greeting");
  CHECK(us.ok());
  CHECK(us.via == "base");
  CHECK(us.text.has_value() && *us.text == "Hello");

  localizer.set_locale("EN");
  CHECK(localizer.locale() == "en");
  const ResolvedText back = localizer.resolve("greeting");
  CHECK(back.via == "base");
  CHECK(back.text.has_value() && *back.text == "Hello");
}

void test_unavailable_locale_keeps_locale() {
  Localizer localizer = make_language_localizer();
  localizer.set_locale("ar-EG");
  localizer.set_locale("fr-FR");
  CHECK(localizer.locale() == "ar-EG");

  const ResolvedText greeting = localizer.resolve("greeting");
  CHECK(greeting.via == "ar");
}

void test_exact_before_language() {
  Localizer localizer = make_mixed_localizer();
  localizer.set_locale("ar-EG");

  const ResolvedText greeting = localizer.resolve("greeting");
  CHECK(greeting.via == "ar-EG");

  const ResolvedText farewell = localizer.resolve("farewell");
  CHECK(farewell.ok());
  CHECK(farewell.via == "ar");
  CHECK(farewell.text.has_value() && *farewell.text == "Goodbye from ar");
}

void test_duplicate_locale_keeps_first() {
  std::vector<LocaleBundle> locales;
  locales.push_back(make_bundle("ar-EG", kArEgSource));
  locales.push_back(make_bundle("ar_EG", kArEgDuplicateSource));
  Localizer localizer(make_bundle("en", kBaseSource), std::move(locales));

  const std::vector<std::string> locales_available = localizer.available();
  CHECK(locales_available.size() == 2);
  CHECK(locales_available.size() == 2 && locales_available[1] == "ar-EG");

  localizer.set_locale("ar-EG");
  const ResolvedText greeting = localizer.resolve("greeting");
  CHECK(greeting.ok());
  CHECK(greeting.via == "ar-EG");
  CHECK(greeting.text.has_value() && *greeting.text == "Hello from ar-EG");
}

void test_available() {
  Localizer localizer = make_mixed_localizer();
  const std::vector<std::string> locales = localizer.available();
  CHECK(locales.size() == 3);
  if (locales.size() != 3) return;
  CHECK(locales[0] == "en");
  CHECK(locales[1] == "ar-EG");
  CHECK(locales[2] == "ar");
}

}  // namespace

void test_non_canonical_tag() {
  Localizer localizer = make_locale_localizer();
  localizer.set_locale("AR_eg");
  CHECK(localizer.locale() == "ar-EG");
  const ResolvedText text = localizer.resolve("greeting");
  CHECK(text.ok());
  CHECK(text.via == "ar-EG");
  CHECK(text.text.has_value() && *text.text == "Hello from ar-EG");
  if (!text.text) return;
}

int main() {
  test_locale_wins_and_base_fallback();
  test_missing_key();
  test_missing_argument_reports_formatter_error();
  test_coverage();
  test_coverage_ignores_locale_only_keys();
  test_empty_base_coverage();
  test_plural_selection();
  test_language_fallback();
  test_base_language_family();
  test_unavailable_locale_keeps_locale();
  test_exact_before_language();
  test_duplicate_locale_keeps_first();
  test_available();
  test_non_canonical_tag();
  if (failures != 0) {
    std::fprintf(stderr, "ui_l10n_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_l10n_test: all checks passed\n");
  return 0;
}
