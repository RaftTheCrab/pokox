// CLI-06: session launch and entitlement (spec 14 "Session launch").
//
// Client requests POST /match/join with game id, version and token. Worker
// verifies entitlement. Matchmaker returns a 30-second HMAC ticket. Client
// verifies and connects. "Entitlement is checked at the Worker; a modified
// client cannot launch a game it does not own."
//
// This header holds both halves as one deterministic decision model: the
// Worker-side join check (entitlement, live version, min client, integrity
// attestation) and the client-side ticket check (expiry, game binding,
// MAC). The MAC is the NET-03 HMAC-SHA256 over a canonical text that binds
// the ticket to one game and one version; a ticket cannot be replayed to
// launch a different game. Integrity is advisory client-side (spec 14
// "client integrity is advisory"), so a mismatch refuses the join at the
// Worker where the real check lives, not inside the client.
#pragma once

#include "poko/net/frame.hpp"  // net::hmac_sha256, constant_time_equal (NET-03)

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client {

inline constexpr std::uint64_t kTicketTtlSeconds = 30;

enum class LaunchError : std::uint8_t {
  none,
  not_entitled,
  version_not_live,
  client_too_old,
  integrity_mismatch,
  ticket_expired,
  ticket_wrong_game,
  ticket_bad_mac,
  malformed,
};

[[nodiscard]] inline const char* launch_error_name(LaunchError error) {
  switch (error) {
    case LaunchError::none: return "none";
    case LaunchError::not_entitled: return "not_entitled";
    case LaunchError::version_not_live: return "version_not_live";
    case LaunchError::client_too_old: return "client_too_old";
    case LaunchError::integrity_mismatch: return "integrity_mismatch";
    case LaunchError::ticket_expired: return "ticket_expired";
    case LaunchError::ticket_wrong_game: return "ticket_wrong_game";
    case LaunchError::ticket_bad_mac: return "ticket_bad_mac";
    case LaunchError::malformed: return "malformed";
  }
  return "unknown";
}

// What the Worker knows about a game at join time.
struct GameLaunchPolicy {
  std::string game_id;
  std::set<std::string> live_word_keys;  // versions currently launchable
  std::uint32_t min_client = 0;
};

// What the Worker knows about the account and the binary it trusts.
struct AccountContext {
  std::set<std::string> entitled_games;
  std::string expected_build_attestation;  // hex digest of the signed build
};

struct JoinRequest {
  std::string game_id;
  std::string word_key;
  std::uint32_t client_build = 0;
  std::string build_attestation;  // what the client claims it is
};

struct LaunchTicket {
  std::string session_id;
  std::string slot_id;
  std::string game_id;
  std::string word_key;
  std::uint64_t issued_at = 0;
  std::uint64_t expires_at = 0;
  std::vector<std::uint8_t> mac;  // 8-byte truncated HMAC (NET-03)
};

namespace launch_detail {
[[nodiscard]] inline std::string ticket_text(const LaunchTicket& t) {
  std::string s = "poko-launch 1\n";
  s += t.session_id; s += '\n';
  s += t.slot_id; s += '\n';
  s += t.game_id; s += '\n';
  s += t.word_key; s += '\n';
  s += std::to_string(t.issued_at); s += '\n';
  s += std::to_string(t.expires_at); s += '\n';
  return s;
}

[[nodiscard]] inline std::vector<std::uint8_t> ticket_mac(const LaunchTicket& t,
                                                           const std::vector<std::uint8_t>& key) {
  const std::string text = ticket_text(t);
  auto full = net::hmac_sha256(key, reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
  full.resize(net::kHmacBytes);
  return full;
}
}  // namespace launch_detail

struct JoinOutcome {
  LaunchError error = LaunchError::none;
  LaunchTicket ticket;  // populated only when error == none
};

class LaunchGate {
 public:
  explicit LaunchGate(std::vector<std::uint8_t> ticket_key) : key_(std::move(ticket_key)) {}

  // Worker-side join: every refusal is checked before a ticket is minted,
  // so a refused join carries no ticket material.
  [[nodiscard]] JoinOutcome join(const JoinRequest& req, const AccountContext& account,
                                 const GameLaunchPolicy& policy, std::string_view session_id,
                                 std::string_view slot_id, std::uint64_t now) const {
    JoinOutcome out;
    if (req.game_id.empty() || req.word_key.empty() || req.game_id != policy.game_id) {
      out.error = LaunchError::malformed;
      return out;
    }
    if (!account.entitled_games.count(req.game_id)) {
      out.error = LaunchError::not_entitled;
      return out;
    }
    if (!policy.live_word_keys.count(req.word_key)) {
      out.error = LaunchError::version_not_live;
      return out;
    }
    if (req.client_build < policy.min_client) {
      out.error = LaunchError::client_too_old;
      return out;
    }
    if (req.build_attestation.empty() || req.build_attestation != account.expected_build_attestation) {
      out.error = LaunchError::integrity_mismatch;
      return out;
    }
    out.ticket.session_id = std::string(session_id);
    out.ticket.slot_id = std::string(slot_id);
    out.ticket.game_id = req.game_id;
    out.ticket.word_key = req.word_key;
    out.ticket.issued_at = now;
    out.ticket.expires_at = now + kTicketTtlSeconds;
    out.ticket.mac = launch_detail::ticket_mac(out.ticket, key_);
    return out;
  }

  // Client-side verify before connecting to the slot. Expiry first, then
  // game binding, then MAC, so a stale or misrouted ticket is refused
  // without a MAC computation on attacker-chosen bytes.
  [[nodiscard]] LaunchError verify(const LaunchTicket& t, std::string_view expected_game,
                                   std::string_view expected_word_key, std::uint64_t now) const {
    if (t.session_id.empty() || t.slot_id.empty() || t.mac.size() != net::kHmacBytes) {
      return LaunchError::malformed;
    }
    if (now >= t.expires_at || t.expires_at - t.issued_at != kTicketTtlSeconds) {
      return LaunchError::ticket_expired;
    }
    if (t.game_id != expected_game || t.word_key != expected_word_key) {
      return LaunchError::ticket_wrong_game;
    }
    const auto expected = launch_detail::ticket_mac(t, key_);
    if (!net::constant_time_equal(expected.data(), t.mac.data(), net::kHmacBytes)) {
      return LaunchError::ticket_bad_mac;
    }
    return LaunchError::none;
  }

 private:
  std::vector<std::uint8_t> key_;
};

}  // namespace poko::client
