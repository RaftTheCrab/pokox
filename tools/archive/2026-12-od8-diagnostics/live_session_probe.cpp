// Commit-pinned verification probe for a real pokox_host process.
#include "poko/client/control/session_client.hpp"
#include "poko/net/tcp_socket.hpp"
#include "poko/net/ws_handshake.hpp"
#include "poko/net/ws_transport.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using poko::client::control::SessionClient;

namespace {
int errors = 0;
void check(bool ok, const std::string& what) {
  if (ok) { std::cout << "PASS " << what << "\n"; return; }
  ++errors; std::cerr << "FAIL " << what << "\n";
}
void prefix(const std::string& got, const std::string& want, const std::string& what) {
  check(got.rfind(want, 0) == 0, what + " got=[" + got + "]");
}
std::string snap_with(SessionClient& c, const std::string& needle, int tries = 80) {
  std::string last;
  for (int i = 0; i < tries; ++i) {
    last = c.poll(100);
    if (!last.empty() && last.find(needle) != std::string::npos) return last;
  }
  return last;
}
void connect(SessionClient& c, std::uint16_t port) { c.connect("127.0.0.1", port, 5000); }

// Raw RFC6455 client used only for malformed-frame refusal checks.
bool raw_handshake_and_send(std::uint16_t port, const std::vector<std::uint8_t>& bytes) {
  auto sock = poko::net::tcp_connect("127.0.0.1", port, 5000);
  const std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
  const std::string request = poko::net::ws_build_request("127.0.0.1", port, key);
  sock.write_all(reinterpret_cast<const std::uint8_t*>(request.data()), request.size(), 5000);
  std::string response;
  std::uint8_t buf[2048];
  for (int i = 0; i < 100 && response.find("\r\n\r\n") == std::string::npos; ++i) {
    if (sock.wait_readable(50) <= 0) continue;
    const auto r = sock.read_some(buf, sizeof(buf));
    if (r.bytes > 0) response.append(reinterpret_cast<const char*>(buf), static_cast<std::size_t>(r.bytes));
  }
  std::string error;
  if (!poko::net::ws_validate_response(response, key, error)) throw std::runtime_error("raw handshake: " + error);
  sock.write_all(bytes.data(), bytes.size(), 5000);
  bool closed = false;
  for (int i = 0; i < 100; ++i) {
    if (sock.wait_readable(20) <= 0) continue;
    const auto r = sock.read_some(buf, sizeof(buf));
    if (r.closed || r.error) { closed = true; break; }
    if (r.bytes <= 0 && !r.would_block) { closed = true; break; }
  }
  sock.close();
  return closed;
}
}

int main(int argc, char** argv) {
  const std::uint16_t port = argc > 1 ? static_cast<std::uint16_t>(std::stoul(argv[1])) : 18778;
  try {
    SessionClient a, b;
    connect(a, port); connect(b, port);
    prefix(a.sign_in("live-a"), "OK SIGNIN ", "A signs in");
    prefix(b.sign_in("live-b"), "OK SIGNIN ", "B signs in");
    prefix(a.join("live-req-a"), "OK JOIN 1 1 ", "A joins");
    prefix(b.join("live-req-b"), "OK JOIN 1 1 ", "B joins same session");
    const auto session = b.ticket().session_id;
    const auto nonce = b.ticket().nonce;
    check(session == a.ticket().session_id, "both clients share session id");
    check(a.send_input(1, 4242) == "ACK accepted 1", "A input accepted");
    check(snap_with(b, "1=4242").find("1=4242") != std::string::npos, "B sees A state before drop");

    b.close(); // abrupt close, no LEAVE
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    check(a.send_input(2, 99) == "ACK accepted 2", "A continues while B disconnected");

    SessionClient back;
    connect(back, port);
    prefix(back.sign_in("live-b"), "OK SIGNIN ", "B signs in on new socket");
    prefix(back.reconnect(session, nonce), "OK RECONNECT ", "B reconnects with kept nonce");
    check(back.joined(), "B adopts reconnect ticket");
    check(snap_with(back, "2=99").find("2=99") != std::string::npos, "B resynchronises missed state");

    SessionClient stale;
    connect(stale, port);
    prefix(stale.sign_in("live-b"), "OK SIGNIN ", "stale probe signs in");
    check(stale.reconnect(session, nonce) == "ERR reconnect", "spent nonce is rejected");
    stale.close();

    // Unmasked client data frame violates RFC6455. It is syntactically complete,
    // so the host must refuse it and remain alive for a subsequent PING.
    check(raw_handshake_and_send(port, {0x82, 0x04, 'P', 'I', 'N', 'G'}), "unmasked client frame is refused");
    SessionClient health;
    connect(health, port);
    check(health.sign_in("health") .rfind("OK SIGNIN ", 0) == 0, "host stays alive after malformed frame");
    health.close();

    check(a.send_leave() == "OK LEAVE", "A leaves cleanly");
    check(back.send_leave() == "OK LEAVE", "B leaves cleanly");
    a.close(); back.close();
  } catch (const std::exception& e) {
    ++errors; std::cerr << "FAIL exception: " << e.what() << "\n";
  }
  if (errors == 0) std::cout << "live_session_probe: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
