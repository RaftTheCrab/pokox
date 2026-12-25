#pragma once

#include "poko/studio/ui_strings.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {

// LOC-03: runtime resolver and fallback. `Localizer` looks a key up in the
// active locale's catalog and, when the key is absent, walks the fallback
// chain — exact locale, primary language, base — so a missing translation
// renders base text instead of the raw key. Only an absent key advances the
// chain; a bundle that has the key but cannot format it reports that failure
// with the bundle it came from. Locale tags match case-insensitively and treat
// `_` as `-`; `set_locale` accepts a tag that resolves to a bundle or shares
// the base's primary language and keeps the current locale otherwise.

struct LocaleBundle {
  std::string locale;  // lookup tag, e.g. "en", "ar-EG"
  StringCatalog catalog;
};

struct ResolvedText {
  std::optional<std::string> text;
  std::string code;  // empty on success
  std::string via;   // bundle locale, or "base" / "none"

  [[nodiscard]] bool ok() const { return text.has_value(); }
  [[nodiscard]] bool operator==(const ResolvedText&) const = default;
};

class Localizer {
 public:
  // The base bundle ends every fallback chain; a bundle whose locale matches
  // the base or an earlier bundle is ignored. The active locale starts at the
  // base's.
  Localizer(LocaleBundle base, std::vector<LocaleBundle> locales = {});

  [[nodiscard]] std::string locale() const { return locale_; }

  // Accepts a tag with an exact bundle, with a bundle for its primary language,
  // or in the base's language family, stored in canonical spelling
  // ("ar_EG" -> "ar-EG").
  void set_locale(std::string_view locale);

  // Resolves through the chain. A key absent everywhere yields code
  // `missing_key`, via `none` and no text; an unknown key in a bundle advances
  // the chain, any other formatter failure is returned with that bundle's name.
  [[nodiscard]] ResolvedText resolve(
      std::string_view key, std::int32_t count = 1,
      const std::vector<std::pair<std::string, std::string>>& args = {}) const;

  // Base keys the active locale bundle defines, 0.0 to 1.0; an empty base
  // reports 1.0.
  [[nodiscard]] double coverage() const;

  // Base first, then bundles in construction order; duplicates ignored.
  [[nodiscard]] std::vector<std::string> available() const;

 private:
  [[nodiscard]] const LocaleBundle* find_bundle(std::string_view normalized) const;
  [[nodiscard]] std::vector<const LocaleBundle*> fallback_chain() const;

  LocaleBundle base_;
  std::vector<LocaleBundle> locales_;
  std::string locale_;
};

}  // namespace poko::studio
