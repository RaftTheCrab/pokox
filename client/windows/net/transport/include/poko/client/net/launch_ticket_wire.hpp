#pragma once

// OD-3 D3: the wire shape of a launch ticket, as the control plane signs it
// (signLaunchTicket) and the matchmake and /v1/tickets/exchange replies both
// carry it. The client rebuilds the LaunchTicket from those fields to run it
// through GameTransport::verify_launch_ticket before opening a socket.

#include "poko/client/control/http_control_client.hpp"
#include "poko/client/launch_gate.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace poko::client::net {

// Hex-decodes the 8-byte truncated HMAC (lowercase hex on the wire).
[[nodiscard]] inline bool hex_to_mac_bytes(std::string_view hex,
                                           std::vector<std::uint8_t>& out) {
  const auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  if (hex.size() % 2 != 0) return false;
  out.clear();
  out.reserve(hex.size() / 2);
  for (std::size_t i = 0; i < hex.size(); i += 2) {
    const int hi = nibble(hex[i]);
    const int lo = nibble(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return !out.empty();
}

// Builds the verifiable LaunchTicket from a matchmake/exchange reply.
// Returns false when the MAC hex does not decode — the caller refuses the
// launch rather than connecting with an unverifiable ticket.
[[nodiscard]] inline bool launch_ticket_from_slot(
    const poko::client::control::MatchmakeSlotInfo& slot,
    poko::client::LaunchTicket& out) {
  out.session_id = slot.session_id;
  out.slot_id = slot.slot_id;
  out.game_id = slot.game_id;
  out.word_key = slot.word_key;
  out.issued_at = slot.issued_at;
  out.expires_at = slot.expires_at;
  return hex_to_mac_bytes(slot.mac_hex, out.mac);
}

}  // namespace poko::client::net
