// MOD-01: moderator hash keys (spec 10). A key is
// HMAC-SHA256(serverSecret, moderatorId|shiftId|nonce), valid for 24 hours,
// bound to one device and consumed by the first successful claim. The server
// stores only the SHA-256 of the token (keyHash) for lookup and audit, so the
// token reveals no moderator identity without the server secret.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kKeyLifetimeSeconds = 24 * 60 * 60;
inline constexpr std::uint64_t kClaimTimeoutSeconds = 2 * 60 * 60;

enum class KeyError : std::uint8_t {
  none,
  empty_secret,
  empty_moderator,
  empty_shift,
  empty_nonce,
  empty_device,
  empty_report,
  unknown_key,
  expired,
  wrong_device,
  already_used,
  shift_case_open,
};

std::string_view name(KeyError error);
std::string_view moderator_explanation(KeyError error);

struct HashKey {
  std::string token;      // handed to the moderator once at issuance
  std::string key_hash;   // lowercase hex SHA-256 of token; stored and audited
  std::string moderator_id;
  std::string shift_id;
  std::string device_id;
  std::uint64_t issued_at = 0;
  std::uint64_t expires_at = 0;
};

struct KeyIssueResult {
  KeyError error = KeyError::none;
  HashKey key;

  [[nodiscard]] bool ok() const { return error == KeyError::none; }
};

// Derives the token without storing anything. Exposed for Workers that return
// the token once and persist only keyHash.
KeyIssueResult issue_key(std::string_view server_secret, std::string_view moderator_id,
                         std::string_view shift_id, std::string_view nonce,
                         std::string_view device_id, std::uint64_t issued_at);

struct KeyClaim {
  std::string moderator_id;
  std::string report_id;
  std::string key_hash;
  std::uint64_t claimed_at = 0;
};

struct KeyClaimResult {
  KeyError error = KeyError::none;
  KeyClaim claim;

  [[nodiscard]] bool ok() const { return error == KeyError::none; }
};

class ModeratorKeyService {
 public:
  explicit ModeratorKeyService(std::string server_secret);

  KeyIssueResult issue(std::string_view moderator_id, std::string_view shift_id,
                       std::string_view nonce, std::string_view device_id,
                       std::uint64_t now);

  // Single-use claim. On success the key is consumed and the claim is appended
  // to the audit trail; a reuse is rejected and appends nothing.
  KeyClaimResult claim(std::string_view token, std::string_view report_id,
                       std::string_view device_id, std::uint64_t now);

  // One case per moderator per shift; a claim older than two hours no longer
  // holds the moderator (the key stays consumed).
  [[nodiscard]] bool shift_case_open(std::string_view moderator_id,
                                     std::uint64_t now) const;

  void resolve_case(std::string_view moderator_id);

  [[nodiscard]] const std::vector<KeyClaim>& claims() const { return claims_; }
  [[nodiscard]] std::size_t issued_count() const { return keys_.size(); }

 private:
  struct StoredKey {
    HashKey key;
    bool used = false;
  };

  std::string secret_;
  std::unordered_map<std::string, StoredKey> keys_;  // by key_hash
  std::unordered_map<std::string, std::uint64_t> open_case_at_;  // by moderator
  std::vector<KeyClaim> claims_;
};

}  // namespace poko::moderation
