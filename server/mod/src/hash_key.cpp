// MOD-01: issuance and single-use consumption of moderator hash keys.
#include "poko/mod/hash_key.hpp"

#include "poko/net/frame.hpp"

#include <array>

namespace poko::moderation {
namespace {

std::string to_hex(const std::vector<std::uint8_t>& bytes) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes.size() * 2);
  for (const std::uint8_t byte : bytes) {
    out.push_back(kDigits[byte >> 4]);
    out.push_back(kDigits[byte & 0x0F]);
  }
  return out;
}

std::string sha256_hex(std::string_view text) {
  const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
  return to_hex(net::Sha256::digest(data, text.size()));
}

std::string hmac_hex(std::string_view secret, std::string_view message) {
  const std::vector<std::uint8_t> key(secret.begin(), secret.end());
  const auto* data = reinterpret_cast<const std::uint8_t*>(message.data());
  return to_hex(net::hmac_sha256(key, data, message.size()));
}

bool stale(std::uint64_t claimed_at, std::uint64_t now) {
  return now >= claimed_at && now - claimed_at >= kClaimTimeoutSeconds;
}

KeyIssueResult reject(KeyError error) {
  KeyIssueResult result;
  result.error = error;
  return result;
}

KeyClaimResult reject_claim(KeyError error) {
  KeyClaimResult result;
  result.error = error;
  return result;
}

}  // namespace

std::string_view name(KeyError error) {
  static constexpr std::array<std::string_view, 12> kNames{
      "none",           "empty_secret", "empty_moderator", "empty_shift",
      "empty_nonce",    "empty_device", "empty_report",    "unknown_key",
      "expired",        "wrong_device", "already_used",    "shift_case_open",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view moderator_explanation(KeyError error) {
  switch (error) {
    case KeyError::none:
      return {};
    case KeyError::empty_secret:
      return "Server secret is missing; no key can be issued.";
    case KeyError::empty_moderator:
      return "A key must belong to a moderator.";
    case KeyError::empty_shift:
      return "A key must belong to a shift.";
    case KeyError::empty_nonce:
      return "A key needs a fresh nonce.";
    case KeyError::empty_device:
      return "A key must be bound to one device.";
    case KeyError::empty_report:
      return "A claim must name the report it consumes the key for.";
    case KeyError::unknown_key:
      return "This key is not recognised; issue a fresh key for the shift.";
    case KeyError::expired:
      return "This key is past its 24-hour lifetime; issue a fresh key.";
    case KeyError::wrong_device:
      return "This key is bound to a different device.";
    case KeyError::already_used:
      return "This key was already spent on a case; issue a fresh key.";
    case KeyError::shift_case_open:
      return "Finish the open case before claiming another one this shift.";
  }
  return {"Unrecognised key error."};
}

KeyIssueResult issue_key(std::string_view server_secret, std::string_view moderator_id,
                         std::string_view shift_id, std::string_view nonce,
                         std::string_view device_id, std::uint64_t issued_at) {
  if (server_secret.empty()) return reject(KeyError::empty_secret);
  if (moderator_id.empty()) return reject(KeyError::empty_moderator);
  if (shift_id.empty()) return reject(KeyError::empty_shift);
  if (nonce.empty()) return reject(KeyError::empty_nonce);
  if (device_id.empty()) return reject(KeyError::empty_device);

  std::string message;
  message.reserve(moderator_id.size() + shift_id.size() + nonce.size() + 2);
  message.append(moderator_id);
  message.push_back('|');
  message.append(shift_id);
  message.push_back('|');
  message.append(nonce);

  KeyIssueResult result;
  result.key.token = hmac_hex(server_secret, message);
  result.key.key_hash = sha256_hex(result.key.token);
  result.key.moderator_id = std::string(moderator_id);
  result.key.shift_id = std::string(shift_id);
  result.key.device_id = std::string(device_id);
  result.key.issued_at = issued_at;
  result.key.expires_at = issued_at + kKeyLifetimeSeconds;
  return result;
}

ModeratorKeyService::ModeratorKeyService(std::string server_secret)
    : secret_(std::move(server_secret)) {}

KeyIssueResult ModeratorKeyService::issue(std::string_view moderator_id,
                                          std::string_view shift_id,
                                          std::string_view nonce,
                                          std::string_view device_id,
                                          std::uint64_t now) {
  KeyIssueResult result =
      issue_key(secret_, moderator_id, shift_id, nonce, device_id, now);
  if (!result.ok()) return result;
  StoredKey stored;
  stored.key = result.key;
  keys_[stored.key.key_hash] = std::move(stored);
  return result;
}

KeyClaimResult ModeratorKeyService::claim(std::string_view token,
                                          std::string_view report_id,
                                          std::string_view device_id,
                                          std::uint64_t now) {
  if (report_id.empty()) return reject_claim(KeyError::empty_report);
  if (device_id.empty()) return reject_claim(KeyError::empty_device);
  if (token.empty()) return reject_claim(KeyError::unknown_key);

  const auto found = keys_.find(sha256_hex(token));
  if (found == keys_.end()) return reject_claim(KeyError::unknown_key);
  StoredKey& stored = found->second;
  if (now >= stored.key.expires_at) return reject_claim(KeyError::expired);
  if (stored.key.device_id != device_id) return reject_claim(KeyError::wrong_device);
  if (stored.used) return reject_claim(KeyError::already_used);

  const auto open = open_case_at_.find(stored.key.moderator_id);
  if (open != open_case_at_.end()) {
    if (!stale(open->second, now)) return reject_claim(KeyError::shift_case_open);
    open_case_at_.erase(open);
  }

  stored.used = true;
  KeyClaim claim;
  claim.moderator_id = stored.key.moderator_id;
  claim.report_id = std::string(report_id);
  claim.key_hash = stored.key.key_hash;
  claim.claimed_at = now;
  claims_.push_back(claim);
  open_case_at_[claim.moderator_id] = now;

  KeyClaimResult result;
  result.claim = std::move(claim);
  return result;
}

bool ModeratorKeyService::shift_case_open(std::string_view moderator_id,
                                          std::uint64_t now) const {
  const auto found = open_case_at_.find(std::string(moderator_id));
  if (found == open_case_at_.end()) return false;
  return !stale(found->second, now);
}

void ModeratorKeyService::resolve_case(std::string_view moderator_id) {
  open_case_at_.erase(std::string(moderator_id));
}

}  // namespace poko::moderation
