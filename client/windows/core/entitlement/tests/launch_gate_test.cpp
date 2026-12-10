#include "poko/client/launch_gate.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::client;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "CLI-06 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  const std::vector<std::uint8_t> key{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  LaunchGate gate(key);

  GameLaunchPolicy policy;
  policy.game_id = "g1";
  policy.live_word_keys = {std::string(32, 'a'), std::string(32, 'b')};
  policy.min_client = 100;

  AccountContext account;
  account.entitled_games = {"g1"};
  account.expected_build_attestation = "genuine-build-digest";

  JoinRequest req;
  req.game_id = "g1";
  req.word_key = std::string(32, 'a');
  req.client_build = 120;
  req.build_attestation = "genuine-build-digest";

  // Happy path mints a 30 s ticket bound to the game and version.
  JoinOutcome ok = gate.join(req, account, policy, "s-1", "slot-1", 1000);
  check(ok.error == LaunchError::none, "genuine join refused");
  check(ok.ticket.expires_at - ok.ticket.issued_at == kTicketTtlSeconds, "ticket TTL not 30 s");
  check(ok.ticket.mac.size() == poko::net::kHmacBytes, "ticket MAC size wrong");
  check(gate.verify(ok.ticket, "g1", std::string(32, 'a'), 1010) == LaunchError::none,
        "genuine ticket refused");

  // Not entitled: no ticket material at all.
  AccountContext stranger = account;
  stranger.entitled_games.clear();
  JoinOutcome denied = gate.join(req, stranger, policy, "s-2", "slot-1", 1000);
  check(denied.error == LaunchError::not_entitled, "unentitled account joined");
  check(denied.ticket.mac.empty() && denied.ticket.session_id.empty(), "refused join carried ticket material");

  // Version not live.
  JoinRequest stale = req;
  stale.word_key = std::string(32, 'c');
  check(gate.join(stale, account, policy, "s-3", "slot-1", 1000).error == LaunchError::version_not_live,
        "non-live version launched");

  // Client too old.
  JoinRequest old = req;
  old.client_build = 99;
  check(gate.join(old, account, policy, "s-4", "slot-1", 1000).error == LaunchError::client_too_old,
        "old client launched");

  // Modified client: attestation does not match the trusted build.
  JoinRequest modified = req;
  modified.build_attestation = "patched-binary";
  check(gate.join(modified, account, policy, "s-5", "slot-1", 1000).error == LaunchError::integrity_mismatch,
        "modified client joined");
  modified.build_attestation.clear();
  check(gate.join(modified, account, policy, "s-5", "slot-1", 1000).error == LaunchError::integrity_mismatch,
        "client with no attestation joined");

  // Wrong game id vs policy is malformed.
  JoinRequest cross = req;
  cross.game_id = "g2";
  check(gate.join(cross, account, policy, "s-6", "slot-1", 1000).error == LaunchError::malformed,
        "cross-game request accepted");

  // Ticket checks: expiry first.
  check(gate.verify(ok.ticket, "g1", std::string(32, 'a'), 1030) == LaunchError::ticket_expired,
        "ticket accepted at exactly expiry");
  check(gate.verify(ok.ticket, "g1", std::string(32, 'a'), 1029) == LaunchError::none,
        "ticket refused one second before expiry");

  // Replay to another game or version is refused.
  check(gate.verify(ok.ticket, "g2", std::string(32, 'a'), 1010) == LaunchError::ticket_wrong_game,
        "ticket replayed to another game");
  check(gate.verify(ok.ticket, "g1", std::string(32, 'b'), 1010) == LaunchError::ticket_wrong_game,
        "ticket replayed to another version");

  // Tampering any signed field breaks the MAC.
  LaunchTicket forged = ok.ticket;
  forged.slot_id = "slot-9";
  check(gate.verify(forged, "g1", std::string(32, 'a'), 1010) == LaunchError::ticket_bad_mac,
        "slot tamper accepted");
  forged = ok.ticket;
  forged.expires_at += 1000;
  forged.issued_at += 1000;  // keep TTL consistent so the MAC check is what fires
  check(gate.verify(forged, "g1", std::string(32, 'a'), 1010) == LaunchError::ticket_bad_mac,
        "lifetime tamper accepted");
  forged = ok.ticket;
  forged.mac[0] ^= 0x01;
  check(gate.verify(forged, "g1", std::string(32, 'a'), 1010) == LaunchError::ticket_bad_mac,
        "MAC bit flip accepted");

  // A ticket minted under another key does not verify here.
  LaunchGate other(std::vector<std::uint8_t>{9, 9, 9, 9});
  JoinOutcome foreign = other.join(req, account, policy, "s-7", "slot-1", 1000);
  check(foreign.error == LaunchError::none, "foreign gate refused genuine join");
  check(gate.verify(foreign.ticket, "g1", std::string(32, 'a'), 1010) == LaunchError::ticket_bad_mac,
        "ticket from another key verified");

  // Malformed ticket.
  LaunchTicket blank;
  check(gate.verify(blank, "g1", std::string(32, 'a'), 1010) == LaunchError::malformed,
        "blank ticket not malformed");

  check(std::string(launch_error_name(LaunchError::integrity_mismatch)) == "integrity_mismatch",
        "error name wrong");

  std::cout << "CLI-06 session launch: modified client cannot join\n";
}
