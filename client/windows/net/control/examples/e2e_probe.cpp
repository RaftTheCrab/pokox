#include "poko/client/control/http_control_client.hpp"
#include "poko/client/net/game_transport.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  std::uint16_t control_port = 8787;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--control-port") {
      control_port = static_cast<std::uint16_t>(std::strtoul(argv[++i], nullptr, 10));
    }
  }

  poko::client::control::HttpControlClient ctrl("127.0.0.1", control_port);
  std::string err;

  // 1. Auth
  poko::client::control::AuthSessionInfo auth;
  if (!ctrl.sign_in("E2EPlayer", "device", auth, &err)) {
    std::cerr << "sign_in failed: " << err << "\n";
    return 1;
  }

  // 2. Catalog
  std::vector<poko::client::control::CatalogGameInfo> games;
  if (!ctrl.fetch_catalog(games, &err) || games.empty()) {
    std::cerr << "fetch_catalog failed: " << err << "\n";
    return 2;
  }

  // 3. Matchmake
  poko::client::control::MatchmakeSlotInfo slot;
  if (!ctrl.matchmake(games[0].game_id, games[0].word_key, slot, &err)) {
    std::cerr << "matchmake failed: " << err << "\n";
    return 3;
  }

  // 4. Connect to live pokox_host WebSocket slot and send input
  poko::client::net::GameTransport transport;
  poko::client::net::TransportEndpoint ep;
  ep.host = slot.host_addr;
  ep.udp_port = slot.udp_port;
  ep.ws_port = slot.ws_port;
  if (!transport.connect_and_join(ep, auth.user_id, "e2e_req_1", 4000)) {
    std::cerr << "connect_and_join failed: " << transport.status().last_error << "\n";
    return 4;
  }

  if (!transport.send_input(1, 7, 2000)) {
    std::cerr << "send_input failed: " << transport.status().last_error << "\n";
    return 5;
  }

  (void)transport.poll_snapshot(100);
  transport.disconnect();
  std::cout << "E2E_OK game=" << games[0].game_id
            << " session=" << transport.status().session_id << "\n";
  return 0;
}
