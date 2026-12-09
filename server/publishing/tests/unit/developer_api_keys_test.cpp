#include "poko/publishing/developer_api_keys.hpp"

#include <cstdlib>
#include <iostream>
#include <set>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "PUB-11 failed: " << message << '\n';
    std::exit(1);
  }
}

// Deterministic test stand-in for the Worker's keyed HMAC. Not cryptography;
// production injects HMAC-SHA256. It deliberately does not contain the input.
std::string test_digest(std::string_view value) {
  std::uint64_t h = 1469598103934665603ull;
  for (unsigned char c : value) {
    h ^= c;
    h *= 1099511628211ull;
  }
  std::string out(32, '\0');
  for (std::size_t i = 0; i < out.size(); ++i) {
    h ^= h >> 12;
    h ^= h << 25;
    h ^= h >> 27;
    out[i] = static_cast<char>((h * 2685821657736338717ull) >> 56);
  }
  return out;
}

std::string secret(char fill) {
  return "pkx_live_" + std::string(40, fill);
}
}  // namespace

int main() {
  using namespace poko::publishing;

  check(constant_time_equal("abc", "abc"), "equal digest refused");
  check(!constant_time_equal("abc", "abd"), "different digest accepted");
  check(!constant_time_equal("abc", "ab"), "different length accepted");

  IssuedApiKey issued;
  DeveloperApiKeys no_hasher({});
  check(no_hasher.issue("k", "dev", "label", secret('a'), {ApiScope::games_read}, {},
                        100, std::nullopt, 60, issued) == ApiKeyError::missing_hasher,
        "missing hasher accepted");

  DeveloperApiKeys keys(test_digest);
  check(keys.issue("", "dev", "label", secret('a'), {ApiScope::games_read}, {},
                   100, std::nullopt, 60, issued) == ApiKeyError::empty_id,
        "empty id accepted");
  check(keys.issue("k-1", "", "label", secret('a'), {ApiScope::games_read}, {},
                   100, std::nullopt, 60, issued) == ApiKeyError::empty_owner,
        "empty owner accepted");
  check(keys.issue("k-1", "dev", "", secret('a'), {ApiScope::games_read}, {},
                   100, std::nullopt, 60, issued) == ApiKeyError::empty_label,
        "empty label accepted");
  check(keys.issue("k-1", "dev", std::string(kApiKeyMaxLabelLength + 1, 'x'), secret('a'),
                   {ApiScope::games_read}, {}, 100, std::nullopt, 60, issued) ==
            ApiKeyError::label_too_long,
        "long label accepted");
  check(keys.issue("k-1", "dev", "label", "short", {ApiScope::games_read}, {},
                   100, std::nullopt, 60, issued) == ApiKeyError::weak_secret,
        "weak secret accepted");
  check(keys.issue("k-1", "dev", "label", secret('a'), {}, {},
                   100, std::nullopt, 60, issued) == ApiKeyError::empty_scopes,
        "empty scopes accepted");
  check(keys.issue("k-1", "dev", "label", secret('a'), {ApiScope::games_read}, {},
                   100, 100, 60, issued) == ApiKeyError::invalid_expiry,
        "past expiry accepted");
  check(keys.issue("k-1", "dev", "label", secret('a'), {ApiScope::games_read}, {},
                   100, std::nullopt, 0, issued) == ApiKeyError::invalid_rate_limit,
        "zero rate accepted");
  check(keys.issue("k-1", "dev", "label", secret('a'), {ApiScope::games_read}, {},
                   100, std::nullopt, kApiKeyMaxRequestsPerMinute + 1, issued) ==
            ApiKeyError::invalid_rate_limit,
        "huge rate accepted");
  check(keys.size() == 0, "a refused key was stored");

  const std::string raw_a = secret('a');
  check(keys.issue("k-1", "dev-1", "CI publish", raw_a,
                   {ApiScope::games_read, ApiScope::releases_publish}, {"g-1"},
                   100, 1000, 2, issued) == ApiKeyError::none,
        "valid issue refused");
  check(issued.id == "k-1" && issued.plaintext == raw_a &&
            issued.prefix == raw_a.substr(0, kApiKeyPrefixLength),
        "one-time issued value wrong");
  const ApiKeyRecord* row = keys.find("k-1");
  check(row && row->digest == test_digest(raw_a) && row->digest != raw_a,
        "raw key retained instead of digest");
  check(row->prefix == issued.prefix && row->prefix.size() == kApiKeyPrefixLength,
        "display prefix wrong");
  check(row->games.size() == 1 && row->games.count("g-1") == 1,
        "game allow-list wrong");

  IssuedApiKey other;
  check(keys.issue("k-1", "dev-1", "dup id", secret('b'), {ApiScope::games_read}, {},
                   100, std::nullopt, 60, other) == ApiKeyError::duplicate_id,
        "duplicate id accepted");
  check(keys.issue("k-2", "dev-1", "dup secret", raw_a, {ApiScope::games_read}, {},
                   100, std::nullopt, 60, other) == ApiKeyError::duplicate_secret,
        "duplicate secret accepted");
  check(keys.size() == 1, "duplicate changed registry");

  // Authentication fails closed without updating usage on any refusal.
  check(keys.authenticate(secret('z'), ApiScope::games_read, "g-1", 200, 0).error ==
            ApiKeyError::unknown_key,
        "unknown key accepted");
  check(keys.authenticate(raw_a, ApiScope::analytics_read, "g-1", 200, 0).error ==
            ApiKeyError::wrong_scope,
        "wrong scope accepted");
  check(keys.authenticate(raw_a, ApiScope::games_read, "g-2", 200, 0).error ==
            ApiKeyError::wrong_game,
        "wrong game accepted");
  check(keys.authenticate(raw_a, ApiScope::games_read, "g-1", 200, 2).error ==
            ApiKeyError::rate_limited,
        "over-budget request accepted");
  check(keys.find("k-1")->use_count == 0 && !keys.find("k-1")->last_used_at,
        "failed auth updated usage");

  const ApiAuthResult ok = keys.authenticate(raw_a, ApiScope::releases_publish, "g-1", 200, 1);
  check(ok && ok.key->id == "k-1" && ok.key->use_count == 1 && ok.key->last_used_at == 200,
        "valid auth refused or usage not recorded");
  check(keys.authenticate(raw_a, ApiScope::games_read, "g-1", 1000, 0).error ==
            ApiKeyError::expired,
        "expired key accepted");

  // Rotation validates the replacement before revoking the original.
  IssuedApiKey rotated;
  check(keys.rotate("nope", "k-2", "rotated", secret('b'), 300, 2000, rotated) ==
            ApiKeyError::unknown_key,
        "unknown key rotated");
  check(keys.rotate("k-1", "k-1", "rotated", secret('b'), 300, 2000, rotated) ==
            ApiKeyError::invalid_rotation,
        "same id rotation accepted");
  check(!keys.find("k-1")->revoked_at, "failed rotation revoked original");
  check(keys.rotate("k-1", "k-2", "rotated", secret('b'), 300, 2000, rotated) ==
            ApiKeyError::none,
        "valid rotation refused");
  check(keys.find("k-1")->revoked_at == 300 && keys.find("k-1")->rotated_to == "k-2" &&
            keys.find("k-2")->rotated_from == "k-1",
        "rotation linkage wrong");
  check(keys.authenticate(raw_a, ApiScope::games_read, "g-1", 301, 0).error ==
            ApiKeyError::revoked,
        "rotated key still accepted");
  check(static_cast<bool>(keys.authenticate(rotated.plaintext, ApiScope::games_read, "g-1", 301, 0)),
        "replacement key refused");
  check(keys.active_count("dev-1") == 1 && keys.list("dev-1").size() == 2,
        "active/list counts wrong after rotation");

  check(keys.revoke("nope", 400) == ApiKeyError::unknown_key, "unknown revoke accepted");
  check(keys.revoke("k-2", 400) == ApiKeyError::none, "revoke refused");
  check(keys.revoke("k-2", 401) == ApiKeyError::revoked, "double revoke accepted");
  check(keys.authenticate(rotated.plaintext, ApiScope::games_read, "g-1", 401, 0).error ==
            ApiKeyError::revoked,
        "revoked replacement accepted");
  check(keys.active_count("dev-1") == 0, "revoked keys counted active");

  // Empty game allow-list means all games owned by the developer (ownership is
  // checked by the API handler before this registry call).
  IssuedApiKey all_games;
  check(keys.issue("k-3", "dev-2", "read only", secret('c'), {ApiScope::games_read}, {},
                   500, std::nullopt, 60, all_games) == ApiKeyError::none,
        "all-games key refused");
  check(static_cast<bool>(keys.authenticate(all_games.plaintext, ApiScope::games_read, "any-game", 501, 0)),
        "empty allow-list did not allow owned game");

  check(name(ApiScope::webhooks_manage) == "webhooks:manage" &&
            name(ApiKeyError::rate_limited) == "rate_limited",
        "enum names wrong");

  std::cout << "PUB-11 developer API keys passed\n";
}
