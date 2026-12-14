#include "poko/client/net/game_transport.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::client;
  using namespace poko::client::net;

  GameTransport transport;
  const std::vector<std::uint8_t> secret = {'p', 'o', 'k', 'o', '_', 'k', 'e', 'y'};

  // 1. Mint a valid 30s HMAC launch ticket and verify it passes.
  LaunchTicket ticket;
  ticket.session_id = "sess_1";
  ticket.slot_id = "slot_local_1";
  ticket.game_id = "poko-arena";
  ticket.word_key = "0123456789abcdef0123456789abcdef";
  ticket.issued_at = 1000;
  ticket.expires_at = 1030;
  ticket.mac = launch_detail::ticket_mac(ticket, secret);

  std::string err;
  CHECK(transport.verify_launch_ticket(ticket, "poko-arena", 1010, secret, &err));
  CHECK(err.empty());

  // 2. Wrong game id and expired ticket must fail closed.
  CHECK(!transport.verify_launch_ticket(ticket, "other-game", 1010, secret, &err));
  CHECK(!err.empty());
  CHECK(!transport.verify_launch_ticket(ticket, "poko-arena", 1050, secret, &err));
  CHECK(!err.empty());

  // 3. Initial disconnected state refuses input.
  CHECK(!transport.status().connected);
  CHECK(!transport.send_input(1, 42));

  return g_failures == 0 ? 0 : 1;
}
