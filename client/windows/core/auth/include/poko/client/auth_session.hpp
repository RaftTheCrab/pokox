#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace poko::client {

// Identity trust ladder (spec 17):
//   Guest    -> offline cached single-player only
//   Basic    -> Firebase sign-in (online play, library, wallet read)
//   Device   -> TOFU device keypair bound (spend, market orders)
//   Verified -> email + age confirmed (sell, publish, payouts)
enum class TrustLevel : std::uint8_t {
  guest = 0,
  basic = 1,
  device = 2,
  verified = 3,
};

[[nodiscard]] inline const char* trust_level_name(TrustLevel level) noexcept {
  switch (level) {
    case TrustLevel::guest:    return "Guest";
    case TrustLevel::basic:    return "Basic";
    case TrustLevel::device:   return "Device";
    case TrustLevel::verified: return "Verified";
  }
  return "Unknown";
}

enum class AuthStatus : std::uint8_t {
  signed_out = 0,
  signing_in = 1,
  signed_in = 2,
};

struct AuthProfile {
  std::string user_id;
  std::string handle;
  std::string device_id;
  std::string session_token;
  TrustLevel trust = TrustLevel::guest;
  std::uint64_t expires_at_epoch_s = 0;
  std::uint64_t pokoin_balance = 0;  // read-only mirror from ledger
};

class AuthSession {
 public:
  [[nodiscard]] bool sign_in_guest(std::string_view handle);
  [[nodiscard]] bool sign_in_token(std::string_view user_id,
                                   std::string_view handle,
                                   std::string_view device_id,
                                   std::string_view session_token,
                                   TrustLevel trust,
                                   std::uint64_t expires_at_epoch_s,
                                   std::uint64_t pokoin_balance = 0);
  void sign_out();

  [[nodiscard]] AuthStatus status() const noexcept { return status_; }
  [[nodiscard]] bool is_signed_in() const noexcept { return status_ == AuthStatus::signed_in; }
  [[nodiscard]] bool is_guest() const noexcept {
    return is_signed_in() && profile_.trust == TrustLevel::guest;
  }
  [[nodiscard]] bool is_expired(std::uint64_t now_epoch_s) const noexcept;
  [[nodiscard]] bool can_play_online(std::uint64_t now_epoch_s) const noexcept;
  [[nodiscard]] const AuthProfile& profile() const noexcept { return profile_; }

 private:
  AuthStatus status_ = AuthStatus::signed_out;
  AuthProfile profile_{};
};

}  // namespace poko::client
