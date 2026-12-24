// VER-09: deterministic GitHub Release plan for client installers.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace poko::publishing {

enum class ClientAssetKind : std::uint8_t { windows_installer, android_apk, manifest, signature };

struct ClientReleaseAsset {
  ClientAssetKind kind{};
  std::string name;
  std::string sha256;
  std::uint64_t size{0};
};

struct GitHubReleasePlan {
  std::string repository;
  std::string tag;
  std::string display_word;
  std::string word_key;
  std::uint64_t position{0};
  std::vector<ClientReleaseAsset> assets;
  std::vector<std::string> download_urls;
};

enum class GitHubReleaseError : std::uint8_t {
  none,
  invalid_repository,
  invalid_word,
  invalid_word_key,
  invalid_position,
  invalid_asset,
  duplicate_asset,
  missing_asset,
};

struct GitHubReleaseResult {
  GitHubReleaseError error{GitHubReleaseError::none};
  std::optional<GitHubReleasePlan> plan;

  [[nodiscard]] bool ok() const { return plan.has_value(); }
};

namespace detail {
[[nodiscard]] inline bool lower_hex(std::string_view text, std::size_t size) {
  if (text.size() != size) return false;
  for (const char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

[[nodiscard]] inline bool valid_repository(std::string_view repository) {
  const auto slash = repository.find('/');
  if (slash == std::string_view::npos || slash == 0 || slash + 1 >= repository.size() ||
      repository.find('/', slash + 1) != std::string_view::npos) return false;
  for (const char c : repository) {
    const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '/';
    if (!safe) return false;
  }
  return true;
}

[[nodiscard]] inline std::string url_encode(std::string_view text) {
  static constexpr char hex[] = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : text) {
    const bool unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                            c == '.' || c == '~';
    if (unreserved) out.push_back(static_cast<char>(c));
    else {
      out.push_back('%');
      out.push_back(hex[c >> 4]);
      out.push_back(hex[c & 0x0f]);
    }
  }
  return out;
}
}  // namespace detail

// Legal Poko words can contain '?' and therefore cannot all be Git ref names.
// The immutable WordKey forms the Git-safe tag; the original word remains the
// release display name and signed manifest field.
[[nodiscard]] inline GitHubReleaseResult plan_github_release(
    std::string_view repository, std::string_view word, std::string_view word_key,
    std::uint64_t position, const std::vector<ClientReleaseAsset>& assets) {
  if (!detail::valid_repository(repository)) return {GitHubReleaseError::invalid_repository, {}};
  if (word.empty()) return {GitHubReleaseError::invalid_word, {}};
  if (!detail::lower_hex(word_key, 32)) return {GitHubReleaseError::invalid_word_key, {}};
  if (position == 0) return {GitHubReleaseError::invalid_position, {}};

  std::array<bool, 4> kinds{};
  std::unordered_set<std::string> names;
  for (const auto& asset : assets) {
    const auto index = static_cast<std::size_t>(asset.kind);
    if (index >= kinds.size() || asset.name.empty() || asset.size == 0 ||
        !detail::lower_hex(asset.sha256, 64)) {
      return {GitHubReleaseError::invalid_asset, {}};
    }
    if (kinds[index] || !names.insert(asset.name).second) {
      return {GitHubReleaseError::duplicate_asset, {}};
    }
    kinds[index] = true;
  }
  for (const bool present : kinds) {
    if (!present) return {GitHubReleaseError::missing_asset, {}};
  }

  GitHubReleasePlan plan;
  plan.repository.assign(repository);
  plan.tag = "pokox-" + std::to_string(position) + "-" + std::string(word_key);
  plan.display_word.assign(word);
  plan.word_key.assign(word_key);
  plan.position = position;
  plan.assets = assets;
  const std::string prefix = "https://github.com/" + plan.repository + "/releases/download/" +
                             detail::url_encode(plan.tag) + "/";
  for (const auto& asset : assets) plan.download_urls.push_back(prefix + detail::url_encode(asset.name));
  return {GitHubReleaseError::none, std::move(plan)};
}

}  // namespace poko::publishing
