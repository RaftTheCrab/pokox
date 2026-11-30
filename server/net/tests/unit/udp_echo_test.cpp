// NET-01 acceptance: two logical processes echo — a server loop on one
// socket, a client on another (its own socket = its own process endpoint),
// a datagram goes out and the exact bytes come back; oversized datagrams
// are rejected; a quiet socket times out with would_block.
#include "poko/net/udp_echo.hpp"

#include <atomic>
#include <iostream>
#include <thread>

using namespace poko::net;

int main() {
  // The server thread increments this, so it must not share the plain counter
  // the main thread mutates through check().
  std::atomic<int> server_errors{0};
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  std::atomic<bool> stop_server{false};

  // Server endpoint: the OS picks a free port, so a busy machine cannot turn
  // this test red and no fixed port has to be probed with netstat or ss.
  UdpSocket server;
  server.open();
  server.bind(0);
  const std::uint16_t port = server.bound_port();
  check(port != 0, "echo server socket bound to an OS-assigned port");
  std::thread server_thread([&] {
    try { echo_server_loop_on(server, [&] { return stop_server.load(); }); }
    catch (const std::exception& e) { std::cerr << "server error: " << e.what() << "\n"; ++server_errors; }
  });

  // Client endpoint (its own socket, i.e. its own process address). The server
  // socket is already bound here, so the first datagram cannot land on an
  // unbound port.
  UdpSocket client;
  client.open();
  std::vector<std::uint8_t> payload{'p', 'o', 'k', 'o', '-', 'e', 'c', 'h', 'o'};
  for (int round = 0; round < 3; ++round) {
    client.send_to("127.0.0.1", port, payload);
    RecvResult reply = client.receive(2000);
    check(reply.error == SocketError::none, "echo reply arrived");
    check(reply.payload == payload, "echo bytes are exact");
  }

  // Oversized datagram rejected client-side before it touches the wire.
  bool oversized_rejected = false;
  try { client.send_to("127.0.0.1", port, std::vector<std::uint8_t>(kMaxDatagramBytes + 1, 0)); }
  catch (const std::exception&) { oversized_rejected = true; }
  check(oversized_rejected, ">1200-byte datagram rejected");

  // Quiet socket: nothing sent to us, receive times out.
  RecvResult quiet = client.receive(50);
  check(quiet.error == SocketError::would_block, "no data yields would_block");

  // Max-size (1200 bytes) datagram round-trips.
  std::vector<std::uint8_t> max_payload(kMaxDatagramBytes, 0xAB);
  client.send_to("127.0.0.1", port, max_payload);
  RecvResult max_reply = client.receive(2000);
  check(max_reply.error == SocketError::none && max_reply.payload == max_payload, "1200-byte datagram round-trips");

  stop_server = true;
  server_thread.join();
  client.close();
  server.close();

  errors += server_errors.load();
  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "udp echo tests passed\n";
  return 0;
}
