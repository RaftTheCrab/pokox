#include "poko/studio/ui_l10n.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {
namespace {

char ascii_lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

char ascii_upper(char c) {
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

std::string lower_tag(std::string_view locale) {
  std::string lowered;
  lowered.reserve(locale.size());
  for (char c : locale) {
    if (c == '_') c = '-';
    lowered.push_back(ascii_lower(c));
  }
  return lowered;
}

std::string canonical_locale(std::string_view locale) {
  std::vector<std::string_view> subtags;
  std::size_t position = 0;
  while (position <= locale.size()) {
    std::size_t end = position;
    while (end < locale.size() && locale[end] != '-' && locale[end] != '_') ++end;
    if (end > position) subtags.push_back(locale.substr(position, end - position));
    if (end == locale.size()) break;
    position = end + 1;
  }

  std::string canonical;
  canonical.reserve(locale.size());
  for (std::size_t i = 0; i < subtags.size(); ++i) {
    if (i != 0) canonical.push_back('-');
    const std::string_view subtag = subtags[i];
    for (std::size_t j = 0; j < subtag.size(); ++j) {
      char c = subtag[j];
      if (i == 0)
        c = ascii_lower(c);
      else if (subtag.size() == 2)
        c = ascii_upper(c);
      else if (subtag.size() == 4 && j == 0)
        c = ascii_upper(c);
      else
        c = ascii_lower(c);
      canonical.push_back(c);
    }
  }
  return canonical;
}

std::string_view primary_language(std::string_view normalized) {
  const std::size_t dash = normalized.find('-');
  return dash == std::string_view::npos ? normalized : normalized.substr(0, dash);
}

}  // namespace

Localizer::Localizer(LocaleBundle base, std::vector<LocaleBundle> locales)
    : base_(std::move(base)), locale_(canonical_locale(base_.locale)) {
  std::vector<std::string> seen{lower_tag(base_.locale)};
  locales_.reserve(locales.size());
  for (LocaleBundle& bundle : locales) {
    const std::string tag = lower_tag(bundle.locale);
    if (std::find(seen.begin(), seen.end(), tag) != seen.end()) continue;
    seen.push_back(tag);
    locales_.push_back(std::move(bundle));
  }
}

void Localizer::set_locale(std::string_view locale) {
  const std::string requested = canonical_locale(locale);
  const std::string normalized = lower_tag(requested);
  const std::string base_tag = lower_tag(base_.locale);
  if (primary_language(normalized) == primary_language(base_tag) ||
      find_bundle(normalized) != nullptr ||
      find_bundle(primary_language(normalized)) != nullptr) {
    locale_ = requested;
  }
}

ResolvedText Localizer::resolve(
    std::string_view key, std::int32_t count,
    const std::vector<std::pair<std::string, std::string>>& args) const {
  for (const LocaleBundle* bundle : fallback_chain()) {
    const FormatResult formatted = format_string(bundle->catalog, key, count, args);
    const std::string via = bundle == &base_ ? std::string("base") : canonical_locale(bundle->locale);
    if (formatted.ok()) return ResolvedText{formatted.text, "", via};
    if (formatted.code != "unknown_key")
      return ResolvedText{std::nullopt, formatted.code, via};
  }
  return ResolvedText{std::nullopt, "missing_key", "none"};
}

double Localizer::coverage() const {
  if (base_.catalog.entries.empty()) return 1.0;
  const LocaleBundle* active = fallback_chain().front();
  std::size_t present = 0;
  for (const StringEntry& entry : base_.catalog.entries)
    if (active->catalog.find(entry.key) != nullptr) ++present;
  return static_cast<double>(present) / static_cast<double>(base_.catalog.entries.size());
}

std::vector<std::string> Localizer::available() const {
  std::vector<std::string> locales{canonical_locale(base_.locale)};
  std::vector<std::string> seen{lower_tag(base_.locale)};
  for (const LocaleBundle& bundle : locales_) {
    const std::string normalized = lower_tag(bundle.locale);
    if (std::find(seen.begin(), seen.end(), normalized) != seen.end()) continue;
    seen.push_back(normalized);
    locales.push_back(canonical_locale(bundle.locale));
  }
  return locales;
}

const LocaleBundle* Localizer::find_bundle(std::string_view normalized) const {
  for (const LocaleBundle& bundle : locales_)
    if (lower_tag(bundle.locale) == normalized) return &bundle;
  return nullptr;
}

std::vector<const LocaleBundle*> Localizer::fallback_chain() const {
  std::vector<const LocaleBundle*> chain;
  const std::string active = lower_tag(locale_);
  if (active == lower_tag(base_.locale)) {
    chain.push_back(&base_);
    return chain;
  }
  const auto push = [&chain](const LocaleBundle* bundle) {
    if (bundle == nullptr) return;
    if (std::find(chain.begin(), chain.end(), bundle) != chain.end()) return;
    chain.push_back(bundle);
  };
  push(find_bundle(active));
  push(find_bundle(primary_language(active)));
  chain.push_back(&base_);
  return chain;
}

}  // namespace poko::studio
