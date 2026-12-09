// PUB-11: developer API keys (plan 02, "ADD developer API keys").
//
// The raw key is shown once at issuance. The registry retains only a display
// prefix and a server-keyed digest supplied by the Worker (normally HMAC-SHA256
// with a secret that is not stored beside the rows). Keys are least-privilege:
// explicit scopes, optional game allow-list, expiry, rate limit, rotation and
// immediate revocation. No scope can grant moderation, identity administration
// or arbitrary ledger writes.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::publishing {

inline constexpr std::size_t kApiKeyMinSecretLength = 32;
inline constexpr std::size_t kApiKeyMaxLabelLength = 80;
inline constexpr std::size_t kApiKeyPrefixLength = 8;
inline constexpr std::uint32_t kApiKeyMaxRequestsPerMinute = 10'000;
inline constexpr std::size_t kApiKeysPerOwner = 20;

// Intentionally narrow. There is no moderator action, identity administration,
// key management, arbitrary ledger write or database scope.
enum class ApiScope : std::uint8_t {
  games_read,
  releases_read,
  releases_publish,
  analytics_read,
  revenue_read,
  webhooks_manage,
};

[[nodiscard]] inline std::string_view name(ApiScope scope) {
  switch (scope) {
    case ApiScope::games_read: return "games:read";
    case ApiScope::releases_read: return "releases:read";
    case ApiScope::releases_publish: return "releases:publish";
    case ApiScope::analytics_read: return "analytics:read";
    case ApiScope::revenue_read: return "revenue:read";
    case ApiScope::webhooks_manage: return "webhooks:manage";
  }
  return "unknown";
}

struct ApiKeyRecord {
  std::string id;
  std::string owner_id;
  std::string label;
  std::string prefix;       // safe display fragment, never enough to authenticate
  std::string digest;       // server-keyed digest, never raw secret
  std::set<ApiScope> scopes;
  std::set<std::string> games;  // empty means all games owned by this developer
  std::uint64_t created_at = 0;
  std::optional<std::uint64_t> expires_at;
  std::optional<std::uint64_t> revoked_at;
  std::optional<std::uint64_t> last_used_at;
  std::uint64_t use_count = 0;
  std::uint32_t requests_per_minute = 60;
  std::optional<std::string> rotated_from;
  std::optional<std::string> rotated_to;
};

struct IssuedApiKey {
  std::string id;
  std::string plaintext;  // caller must show once and discard
  std::string prefix;
};

enum class ApiKeyError : std::uint8_t {
  none,
  missing_hasher,
  empty_id,
  empty_owner,
  empty_label,
  label_too_long,
  weak_secret,
  empty_digest,
  empty_scopes,
  invalid_expiry,
  invalid_rate_limit,
  duplicate_id,
  duplicate_secret,
  owner_key_limit,
  unknown_key,
  revoked,
  expired,
  wrong_scope,
  wrong_game,
  rate_limited,
  invalid_rotation,
};

[[nodiscard]] inline std::string_view name(ApiKeyError error) {
  switch (error) {
    case ApiKeyError::none: return "none";
    case ApiKeyError::missing_hasher: return "missing_hasher";
    case ApiKeyError::empty_id: return "empty_id";
    case ApiKeyError::empty_owner: return "empty_owner";
    case ApiKeyError::empty_label: return "empty_label";
    case ApiKeyError::label_too_long: return "label_too_long";
    case ApiKeyError::weak_secret: return "weak_secret";
    case ApiKeyError::empty_digest: return "empty_digest";
    case ApiKeyError::empty_scopes: return "empty_scopes";
    case ApiKeyError::invalid_expiry: return "invalid_expiry";
    case ApiKeyError::invalid_rate_limit: return "invalid_rate_limit";
    case ApiKeyError::duplicate_id: return "duplicate_id";
    case ApiKeyError::duplicate_secret: return "duplicate_secret";
    case ApiKeyError::owner_key_limit: return "owner_key_limit";
    case ApiKeyError::unknown_key: return "unknown_key";
    case ApiKeyError::revoked: return "revoked";
    case ApiKeyError::expired: return "expired";
    case ApiKeyError::wrong_scope: return "wrong_scope";
    case ApiKeyError::wrong_game: return "wrong_game";
    case ApiKeyError::rate_limited: return "rate_limited";
    case ApiKeyError::invalid_rotation: return "invalid_rotation";
  }
  return "unknown";
}

struct ApiAuthResult {
  ApiKeyError error = ApiKeyError::unknown_key;
  const ApiKeyRecord* key = nullptr;

  [[nodiscard]] explicit operator bool() const {
    return error == ApiKeyError::none && key != nullptr;
  }
};

using ApiKeyDigest = std::function<std::string(std::string_view)>;

// Length-independent result after the early length check. Real rows use a
// fixed-length digest (e.g. 32 bytes), so the loop does not disclose a matching
// prefix.
[[nodiscard]] inline bool constant_time_equal(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  unsigned char diff = 0;
  for (std::size_t i = 0; i < a.size(); ++i) {
    diff = static_cast<unsigned char>(diff |
        (static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i])));
  }
  return diff == 0;
}

class DeveloperApiKeys {
 public:
  explicit DeveloperApiKeys(ApiKeyDigest digest) : digest_(std::move(digest)) {}

  ApiKeyError issue(std::string_view id, std::string_view owner_id,
                    std::string_view label, std::string plaintext,
                    std::set<ApiScope> scopes, std::set<std::string> games,
                    std::uint64_t now, std::optional<std::uint64_t> expires_at,
                    std::uint32_t requests_per_minute, IssuedApiKey& issued) {
    if (!digest_) return ApiKeyError::missing_hasher;
    if (id.empty()) return ApiKeyError::empty_id;
    if (owner_id.empty()) return ApiKeyError::empty_owner;
    if (label.empty()) return ApiKeyError::empty_label;
    if (label.size() > kApiKeyMaxLabelLength) return ApiKeyError::label_too_long;
    if (plaintext.size() < kApiKeyMinSecretLength) return ApiKeyError::weak_secret;
    if (scopes.empty()) return ApiKeyError::empty_scopes;
    if (expires_at && *expires_at <= now) return ApiKeyError::invalid_expiry;
    if (requests_per_minute == 0 || requests_per_minute > kApiKeyMaxRequestsPerMinute) {
      return ApiKeyError::invalid_rate_limit;
    }
    if (keys_.count(std::string(id)) != 0) return ApiKeyError::duplicate_id;
    if (active_count(owner_id) >= kApiKeysPerOwner) return ApiKeyError::owner_key_limit;

    const std::string digest = digest_(plaintext);
    if (digest.empty()) return ApiKeyError::empty_digest;
    for (const auto& entry : keys_) {
      if (constant_time_equal(entry.second.digest, digest)) return ApiKeyError::duplicate_secret;
    }

    ApiKeyRecord row;
    row.id.assign(id);
    row.owner_id.assign(owner_id);
    row.label.assign(label);
    row.prefix = plaintext.substr(0, std::min(kApiKeyPrefixLength, plaintext.size()));
    row.digest = digest;
    row.scopes = std::move(scopes);
    row.games = std::move(games);
    row.created_at = now;
    row.expires_at = expires_at;
    row.requests_per_minute = requests_per_minute;

    issued.id = row.id;
    issued.plaintext = std::move(plaintext);
    issued.prefix = row.prefix;
    keys_.emplace(row.id, std::move(row));
    return ApiKeyError::none;
  }

  ApiKeyError revoke(std::string_view id, std::uint64_t now) {
    ApiKeyRecord* row = find_mut(id);
    if (row == nullptr) return ApiKeyError::unknown_key;
    if (row->revoked_at) return ApiKeyError::revoked;
    row->revoked_at = now;
    return ApiKeyError::none;
  }

  // Issues a replacement and revokes the old key atomically from the caller's
  // point of view: validation for the new row happens before the old is changed.
  ApiKeyError rotate(std::string_view old_id, std::string_view new_id,
                     std::string_view label, std::string plaintext,
                     std::uint64_t now, std::optional<std::uint64_t> expires_at,
                     IssuedApiKey& issued) {
    ApiKeyRecord* old = find_mut(old_id);
    if (old == nullptr) return ApiKeyError::unknown_key;
    if (old->revoked_at) return ApiKeyError::revoked;
    if (new_id.empty() || new_id == old_id) return ApiKeyError::invalid_rotation;

    const std::set<ApiScope> scopes = old->scopes;
    const std::set<std::string> games = old->games;
    const std::string owner = old->owner_id;
    const std::uint32_t rate = old->requests_per_minute;
    const ApiKeyError result = issue(new_id, owner, label, std::move(plaintext),
                                     scopes, games, now, expires_at, rate, issued);
    if (result != ApiKeyError::none) return result;

    // Re-find: insertion may have invalidated implementation-specific pointers
    // if the container changes in a future refactor.
    old = find_mut(old_id);
    ApiKeyRecord* replacement = find_mut(new_id);
    old->revoked_at = now;
    old->rotated_to = std::string(new_id);
    replacement->rotated_from = std::string(old_id);
    return ApiKeyError::none;
  }

  // `requests_in_current_minute` comes from the Worker/edge rate limiter; the
  // registry owns the configured budget but not distributed counter state.
  ApiAuthResult authenticate(std::string_view plaintext, ApiScope required,
                             std::string_view game_id, std::uint64_t now,
                             std::uint32_t requests_in_current_minute) {
    if (!digest_) return {ApiKeyError::missing_hasher, nullptr};
    if (plaintext.size() < kApiKeyMinSecretLength) return {ApiKeyError::unknown_key, nullptr};
    const std::string digest = digest_(plaintext);
    if (digest.empty()) return {ApiKeyError::empty_digest, nullptr};

    ApiKeyRecord* row = nullptr;
    for (auto& entry : keys_) {
      if (constant_time_equal(entry.second.digest, digest)) {
        row = &entry.second;
        break;
      }
    }
    if (row == nullptr) return {ApiKeyError::unknown_key, nullptr};
    if (row->revoked_at) return {ApiKeyError::revoked, nullptr};
    if (row->expires_at && now >= *row->expires_at) return {ApiKeyError::expired, nullptr};
    if (row->scopes.count(required) == 0) return {ApiKeyError::wrong_scope, nullptr};
    if (!row->games.empty() && row->games.count(std::string(game_id)) == 0) {
      return {ApiKeyError::wrong_game, nullptr};
    }
    if (requests_in_current_minute >= row->requests_per_minute) {
      return {ApiKeyError::rate_limited, nullptr};
    }
    row->last_used_at = now;
    row->use_count += 1;
    return {ApiKeyError::none, row};
  }

  [[nodiscard]] const ApiKeyRecord* find(std::string_view id) const {
    const auto it = keys_.find(std::string(id));
    return it == keys_.end() ? nullptr : &it->second;
  }

  [[nodiscard]] std::size_t active_count(std::string_view owner_id) const {
    std::size_t n = 0;
    for (const auto& entry : keys_) {
      if (entry.second.owner_id == owner_id && !entry.second.revoked_at) ++n;
    }
    return n;
  }

  [[nodiscard]] std::vector<std::string> list(std::string_view owner_id) const {
    std::vector<std::string> ids;
    for (const auto& entry : keys_) {
      if (entry.second.owner_id == owner_id) ids.push_back(entry.second.id);
    }
    return ids;
  }

  [[nodiscard]] std::size_t size() const { return keys_.size(); }

 private:
  ApiKeyRecord* find_mut(std::string_view id) {
    const auto it = keys_.find(std::string(id));
    return it == keys_.end() ? nullptr : &it->second;
  }

  ApiKeyDigest digest_;
  std::map<std::string, ApiKeyRecord> keys_;
};

}  // namespace poko::publishing
