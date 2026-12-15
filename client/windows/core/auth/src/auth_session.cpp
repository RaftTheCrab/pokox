#include "poko/client/auth_session.hpp"

namespace poko::client {

bool AuthSession::sign_in_guest(std::string_view handle) {
  if (handle.empty() || handle.size() > 32) return false;
  profile_ = AuthProfile{};
  profile_.user_id = "guest";
  profile_.handle = std::string(handle);
  profile_.trust = TrustLevel::guest;
  status_ = AuthStatus::signed_in;
  return true;
}

bool AuthSession::sign_in_token(std::string_view user_id,
                                std::string_view handle,
                                std::string_view device_id,
                                std::string_view session_token,
                                TrustLevel trust,
                                std::uint64_t expires_at_epoch_s,
                                std::uint64_t pokoin_balance) {
  if (user_id.empty() || handle.empty() || session_token.empty()) return false;
  if (trust == TrustLevel::guest) return false;
  profile_ = AuthProfile{};
  profile_.user_id = std::string(user_id);
  profile_.handle = std::string(handle);
  profile_.device_id = std::string(device_id);
  profile_.session_token = std::string(session_token);
  profile_.trust = trust;
  profile_.expires_at_epoch_s = expires_at_epoch_s;
  profile_.pokoin_balance = pokoin_balance;
  status_ = AuthStatus::signed_in;
  return true;
}

void AuthSession::sign_out() {
  status_ = AuthStatus::signed_out;
  profile_ = AuthProfile{};
}

bool AuthSession::is_expired(std::uint64_t now_epoch_s) const noexcept {
  if (!is_signed_in()) return true;
  if (profile_.trust == TrustLevel::guest) return false;
  return profile_.expires_at_epoch_s != 0 && now_epoch_s >= profile_.expires_at_epoch_s;
}

bool AuthSession::can_play_online(std::uint64_t now_epoch_s) const noexcept {
  return is_signed_in() && !is_guest() && !is_expired(now_epoch_s);
}

}  // namespace poko::client
