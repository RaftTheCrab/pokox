// DEMO-03 acceptance: a real client joins a real host over a real loopback
// WebSocket — upgrade, SIGNIN, JOIN, tick snapshots, framed INPUT, LEAVE —
// and the listener survives handshakes it must refuse.
#include "poko/client/control/session_client.hpp"
#include "poko/host/ws_host.hpp"

#include "support/test_tokens.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

int errors = 0;

void check(bool ok, const char* what) {
  if (ok) return;
  ++errors;
  std::cerr << "FAIL: " << what << "\n";
}

void eq(const std::string& got, const std::string& want, const char* what) {
  if (got == want) return;
  ++errors;
  std::cerr << "FAIL: " << what << " (got \"" << got << "\", want \"" << want << "\")\n";
}

void starts_with(const std::string& got, const std::string& prefix, const char* what) {
  if (got.rfind(prefix, 0) == 0) return;
  ++errors;
  std::cerr << "FAIL: " << what << " (got \"" << got << "\", want prefix \"" << prefix << "\")\n";
}

std::unique_ptr<poko::host::HostServer> make_host(std::uint32_t slots) {
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1; // seconds are ticks, as in host_test: queue ETAs stay legible
  cfg.ticket_secret = "demo-secret";
  // OD-1 D1: SIGNIN carries Firebase ID tokens, so the in-process host gets
  // the deterministic test issuer — real-shape tokens, HMAC-signed.
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "demo schema parses");
  auto host = std::make_unique<poko::host::HostServer>(std::move(cfg), 1);
  for (std::uint32_t i = 1; i <= slots; ++i) check(host->add_slot(i, 0), "slot registered");
  return host;
}

// The host's own loop: one thread servicing sockets and stepping ticks, the way
// main.cpp does with a UDP socket beside the WebSocket listener.
struct ServerLoop {
  poko::host::HostServer& host;
  poko::host::WsHost& ws;
  std::atomic<bool> running{true};
  std::uint64_t tick = 0;
  std::thread thread;

  void start() {
    thread = std::thread([this] { run(); });
  }

  void stop() {
    running = false;
    if (thread.joinable()) thread.join();
  }

  void run() {
    auto next_tick = std::chrono::steady_clock::now();
    while (running.load()) {
      ws.poll(tick, 2);
      const auto now = std::chrono::steady_clock::now();
      if (now >= next_tick) {
        ++tick;
        for (const auto& out : host.tick(tick)) ws.deliver(out);
        next_tick = now + std::chrono::milliseconds(250);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
};

std::string await_snapshot(poko::client::control::SessionClient& client, const std::string& needle) {
  std::string snap;
  for (int i = 0; i < 60; ++i) {
    snap = client.poll(50);
    if (!snap.empty() && snap.find(needle) != std::string::npos) return snap;
  }
  return snap;
}

// A raw RFC 6455 client: completes the upgrade, writes `bytes` verbatim and
// reports whether the host then closed the socket. Used to send frames a
// conforming SessionClient can never produce.
bool host_closes_after(std::uint16_t port, const std::vector<std::uint8_t>& bytes) {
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
  if (!poko::net::ws_validate_response(response, key, error)) {
    throw std::runtime_error("raw handshake: " + error);
  }
  sock.write_all(bytes.data(), bytes.size(), 5000);
  bool closed = false;
  for (int i = 0; i < 100 && !closed; ++i) {
    if (sock.wait_readable(20) <= 0) continue;
    const auto r = sock.read_some(buf, sizeof(buf));
    if (r.closed || r.error) closed = true;
    else if (r.bytes <= 0 && !r.would_block) closed = true;
  }
  sock.close();
  return closed;
}

} // namespace

int main() {
  auto host = make_host(1);
  poko::host::WsHost ws(*host, 0); // ephemeral port: parallel test runs never collide
  check(ws.port() != 0, "websocket listener bound an ephemeral port");

  ServerLoop loop{*host, ws};
  loop.start();

  poko::client::control::SessionClient client;
  try {
    client.connect("127.0.0.1", ws.port());
  } catch (const std::exception& e) {
    std::cerr << "FAIL: websocket connect: " << e.what() << "\n";
    loop.stop();
    return 1;
  }
  check(client.connected(), "client completed the websocket upgrade");

  eq(client.sign_in(poko::test_tokens::make_token("alice-fb")), "OK SIGNIN u-000000000001", "sign-in over websocket");
  starts_with(client.join("req-1"), "OK JOIN 1 1 ", "join hands session 1 / slot 1");
  check(client.joined(), "client adopted the session ticket");
  check(client.ticket().frame_key.size() == 16, "ticket carries a 16-byte frame key");

  const std::string first_snap = await_snapshot(client, "SNAP ");
  starts_with(first_snap, "SNAP ", "tick snapshots arrive over the websocket");

  eq(client.send_input(1, 42), "ACK accepted 1", "framed input accepted over the websocket");
  const std::string projected = await_snapshot(client, "1=42");
  check(projected.find("1=42") != std::string::npos, "snapshot projects the accepted input");

  poko::client::control::SessionClient second;
  second.connect("127.0.0.1", ws.port());
  eq(second.sign_in(poko::test_tokens::make_token("bob-fb")), "OK SIGNIN u-000000000002", "second client signs in");
  starts_with(second.join("req-2"), "OK JOIN 1 1 ", "a second client joins the same live session");
  check(second.joined() && second.ticket().frame_key != client.ticket().frame_key,
        "each client gets its own frame key");
  second.close();

  {
    // A plain HTTP request is not an upgrade: the listener must drop it and
    // keep serving.
    auto raw = poko::net::tcp_connect("127.0.0.1", ws.port());
    const std::string garbage = "GET / HTTP/1.1\r\nHost: x\r\n\r\n";
    raw.write_all(reinterpret_cast<const std::uint8_t*>(garbage.data()), garbage.size());
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
  }

  poko::client::control::SessionClient third;
  try {
    third.connect("127.0.0.1", ws.port());
  } catch (const std::exception& e) {
    std::cerr << "FAIL: reconnect after a refused handshake: " << e.what() << "\n";
    loop.stop();
    return 1;
  }
  eq(third.sign_in(poko::test_tokens::make_token("carol-fb")), "OK SIGNIN u-000000000003", "listener survives a refused handshake");
  third.close();

  // RFC 6455 section 5.1: a client frame without the mask bit must fail the
  // connection, for data and control frames alike, and the listener keeps
  // serving afterwards.
  try {
    check(host_closes_after(ws.port(), {0x82, 0x04, 'P', 'I', 'N', 'G'}),
          "unmasked client binary frame fails the connection");
    check(host_closes_after(ws.port(), {0x89, 0x00}),
          "unmasked client ping frame fails the connection");
  } catch (const std::exception& e) {
    ++errors;
    std::cerr << "FAIL: unmasked-frame probe: " << e.what() << "\n";
  }

  poko::client::control::SessionClient fourth;
  try {
    fourth.connect("127.0.0.1", ws.port());
    eq(fourth.sign_in(poko::test_tokens::make_token("dave-fb")), "OK SIGNIN u-000000000004", "listener survives refused unmasked frames");
    fourth.close();
  } catch (const std::exception& e) {
    ++errors;
    std::cerr << "FAIL: connect after refused unmasked frames: " << e.what() << "\n";
  }

  eq(client.send_leave(), "OK LEAVE", "leave over the websocket");

  client.close();
  loop.stop();
  ws.close_all();
  if (errors == 0) std::cout << "session_client_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
