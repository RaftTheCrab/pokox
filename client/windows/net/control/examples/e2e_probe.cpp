#include "poko/client/control/http_control_client.hpp"
#include "poko/client/net/game_transport.hpp"
#include "poko/client/net/launch_ticket_wire.hpp"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>

// OD-2 D1: the probe's bootstrap token. Production clients obtain a Firebase
// ID token via the Identity Toolkit REST flow (HttpControlClient::sign_in);
// this probe runs against the repo's published TEST keypair through the
// POKOX_TEST_FB_TOKEN env hook — the same published-in-repo key the identity
// e2e uses, so it can never sign anything real.
#ifndef POKOX_TEST_FB_TOKEN
#define POKOX_TEST_FB_TOKEN ""
#endif

int main(int argc, char** argv) {
  std::uint16_t control_port = 8787;
  std::string fb_token = POKOX_TEST_FB_TOKEN;
  // OD-3 D3: the handle-exchange leg's inputs. --word/--handle are the deep
  // link's payload (the harness plays the portal: it matchmakes the clicked
  // game and stores the handle); --ticket-secret enables local MAC
  // verification of the exchanged ticket, a staging hook like --fb-token.
  std::string word;
  std::string handle;
  std::string ticket_secret;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--control-port") {
      control_port = static_cast<std::uint16_t>(std::strtoul(argv[++i], nullptr, 10));
    } else if (std::string(argv[i]) == "--fb-token") {
      fb_token = argv[++i];
    } else if (std::string(argv[i]) == "--word") {
      word = argv[++i];
    } else if (std::string(argv[i]) == "--handle") {
      handle = argv[++i];
    } else if (std::string(argv[i]) == "--ticket-secret") {
      ticket_secret = argv[++i];
    }
  }
  if (fb_token.empty()) {
    if (const char* env = std::getenv("POKOX_TEST_FB_TOKEN")) fb_token = env;
  }
  if (fb_token.empty()) {
    std::cerr << "no Firebase ID token: pass --fb-token T or set $POKOX_TEST_FB_TOKEN\n";
    return 5;
  }
  if (word.empty() != handle.empty()) {
    std::cerr << "the handle leg needs both --word W and --handle H\n";
    return 6;
  }

  poko::client::control::HttpControlClient ctrl("127.0.0.1", control_port);
  std::string err;

  // 1. Auth (verified identity: the token is verified by the control plane)
  poko::client::control::AuthSessionInfo auth;
  if (!ctrl.sign_in_with_token(fb_token, "E2EPlayer", auth, &err)) {
    std::cerr << "sign_in failed: " << err << "\n";
    return 1;
  }

  // 2. Game selection: handle exchange (OD-3 D3) or the legacy games[0] pick.
  poko::client::control::MatchmakeSlotInfo slot;
  std::string expected_game;
  if (!handle.empty()) {
    // The clicked word resolves against the live catalog (public read) —
    // the client-side stand-in for the portal's word->game_id resolution.
    std::vector<poko::client::control::CatalogGameInfo> games;
    if (!ctrl.fetch_catalog(games, &err) || games.empty()) {
      std::cerr << "fetch_catalog failed: " << err << "\n";
      return 2;
    }
    std::string clicked_id;
    for (const auto& g : games) {
      if (g.live_word == word) {
        clicked_id = g.game_id;
        break;
      }
    }
    if (clicked_id.empty()) {
      std::cerr << "clicked word not in catalog: " << word << "\n";
      return 6;
    }
    if (clicked_id == games[0].game_id) {
      std::cerr << "e2e setup error: clicked game is games[0] — the "
                   "not-games[0] assertion would be vacuous\n";
      return 7;
    }

    // 3. Exchange the handle for the launch ticket (Firebase/match tier).
    if (!ctrl.exchange_launch_ticket(handle, word, fb_token, slot, &err)) {
      std::cerr << "exchange failed: " << err << "\n";
      return 3;
    }
    // The load-bearing assertion: the session went to the clicked game,
    // not games[0].
    if (slot.game_id != clicked_id) {
      std::cerr << "TICKET MISMATCH: exchange returned game " << slot.game_id
                << ", clicked " << clicked_id << "\n";
      return 8;
    }

    // Single-use by construction: a replayed handle must be refused with the
    // honest 410 error string the launch flow surfaces to the player.
    poko::client::control::MatchmakeSlotInfo replay;
    std::string replay_err;
    if (ctrl.exchange_launch_ticket(handle, word, fb_token, replay, &replay_err) ||
        replay_err != "handle_expired_or_used") {
      std::cerr << "replayed handle was not refused as single-use: "
                << replay_err << "\n";
      return 9;
    }

    if (!ticket_secret.empty()) {
      poko::client::LaunchTicket ticket;
      if (!poko::client::net::launch_ticket_from_slot(slot, ticket)) {
        std::cerr << "launch failed: malformed ticket from exchange\n";
        return 9;
      }
      const std::vector<std::uint8_t> key(ticket_secret.begin(), ticket_secret.end());
      std::string verr;
      if (!poko::client::net::GameTransport().verify_launch_ticket(
              ticket, slot.game_id, std::uint64_t(std::time(nullptr)), key, &verr)) {
        std::cerr << "launch failed: ticket rejected: " << verr << "\n";
        return 9;
      }
    }
    expected_game = clicked_id;
  } else {
    // 2a. Legacy leg preserved: catalog, then the first row.
    std::vector<poko::client::control::CatalogGameInfo> games;
    if (!ctrl.fetch_catalog(games, &err) || games.empty()) {
      std::cerr << "fetch_catalog failed: " << err << "\n";
      return 2;
    }
    if (!ctrl.matchmake(games[0].game_id, games[0].word_key, fb_token, slot, &err)) {
      std::cerr << "matchmake failed: " << err << "\n";
      return 3;
    }
    expected_game = games[0].game_id;
  }

  // 4. Connect to live pokox_host WebSocket slot and send input
  poko::client::net::GameTransport transport;
  poko::client::net::TransportEndpoint ep;
  ep.host = slot.host_addr;
  ep.udp_port = slot.udp_port;
  ep.ws_port = slot.ws_port;
  if (!transport.connect_and_join(ep, fb_token, "e2e_req_1", 4000)) {
    std::cerr << "connect_and_join failed: " << transport.status().last_error << "\n";
    return 4;
  }

  if (!transport.send_input(1, 7, 2000)) {
    std::cerr << "send_input failed: " << transport.status().last_error << "\n";
    return 5;
  }

  (void)transport.poll_snapshot(100);
  transport.disconnect();
  std::cout << "E2E_OK game=" << expected_game
            << " session=" << transport.status().session_id << "\n";
  return 0;
}
