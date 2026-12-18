// DEMO-INT-01 acceptance: two players share one hosted session over a real
// loopback WebSocket. One of them drops and resumes with RECONNECT: the other
// keeps playing, the returning player keeps its seat (same authority client),
// and no ghost endpoint is left in the session.
#include "poko/client/control/session_client.hpp"
#include "poko/host/ws_host.hpp"

#include "support/test_tokens.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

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
  cfg.tick_hz = 1;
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

struct ServerLoop {
  poko::host::HostServer& host;
  poko::host::WsHost& ws;
  std::atomic<bool> running{true};
  std::uint64_t tick = 0;
  std::thread thread;

  void start() { thread = std::thread([this] { run(); }); }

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

bool connect(poko::client::control::SessionClient& client, std::uint16_t port, const char* who) {
  try {
    client.connect("127.0.0.1", port);
    return true;
  } catch (const std::exception& e) {
    std::cerr << "FAIL: " << who << " connect: " << e.what() << "\n";
    ++errors;
    return false;
  }
}

} // namespace

int main() {
  auto host = make_host(1);
  poko::host::WsHost ws(*host, 0);

  ServerLoop loop{*host, ws};
  loop.start();

  poko::client::control::SessionClient alice;
  poko::client::control::SessionClient bob;
  if (!connect(alice, ws.port(), "alice") || !connect(bob, ws.port(), "bob")) {
    loop.stop();
    return 1;
  }

  eq(alice.sign_in(poko::test_tokens::make_token("alice-fb")), "OK SIGNIN u-000000000001", "first player signs in");
  eq(bob.sign_in(poko::test_tokens::make_token("bob-fb")), "OK SIGNIN u-000000000002", "second player signs in");
  starts_with(alice.join("req-a"), "OK JOIN 1 1 ", "first player joins the session");
  starts_with(bob.join("req-b"), "OK JOIN 1 1 ", "second player joins the same session");

  const std::uint32_t session = alice.ticket().session_id;
  const auto alice_seat = host->session_client_of(session, "u-000000000001");
  const auto bob_seat = host->session_client_of(session, "u-000000000002");
  check(alice_seat != 0 && bob_seat != 0, "both players hold an authority client");
  check(alice_seat != bob_seat, "the two players are distinct clients");
  check(host->session_clients(session) == 2, "the session holds both endpoints");

  eq(alice.send_input(1, 42), "ACK accepted 1", "first player's input lands");
  check(await_snapshot(alice, "1=42").find("1=42") != std::string::npos, "first player sees its input");
  check(await_snapshot(bob, "1=42").find("1=42") != std::string::npos, "the same snapshot reaches the second player");

  // Bob drops without LEAVE and comes back on a new connection with the
  // session id and nonce he kept. Alice must not notice.
  const std::uint64_t kept_nonce = bob.ticket().nonce;
  check(bob.ticket().nonce != alice.ticket().nonce,
        "two players joining in the same second hold distinct nonces");
  bob.close();
  // The disconnect hook notices the dropped socket on the next poll: the
  // endpoint leaves the session immediately instead of waiting for (or
  // missing) the reconnect, while Bob's seat waits for his ticket nonce.
  for (int i = 0; i < 200 && host->session_clients(session) != 1; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  check(host->session_clients(session) == 1,
        "the dropped endpoint leaves the session before any reconnect");
  check(host->session_client_of(session, "u-000000000002") == bob_seat,
        "the dropped player's seat survives the disconnect");
  check(host->session_client_of(session, "u-000000000001") == alice_seat,
        "the disconnect does not touch the other player's endpoint");
  check(host->peer_count() == 1, "the dead peer record is gone");
  std::this_thread::sleep_for(std::chrono::milliseconds(120));

  poko::client::control::SessionClient bob_back;
  if (!connect(bob_back, ws.port(), "bob (reconnect)")) {
    loop.stop();
    return 1;
  }
  eq(bob_back.sign_in(poko::test_tokens::make_token("bob-fb")), "OK SIGNIN u-000000000002", "returning player signs in");
  starts_with(bob_back.reconnect(session, kept_nonce), "OK RECONNECT 1 1 ", "returning player resumes the session");
  check(bob_back.joined() && !bob_back.ticket().frame_key.empty(), "reconnect hands back a usable ticket");

  check(host->session_client_of(session, "u-000000000002") == bob_seat,
        "the returning player keeps its seat (same authority client)");
  check(host->session_client_of(session, "u-000000000001") == alice_seat,
        "the other player's seat is untouched");
  check(host->session_clients(session) == 2, "no ghost endpoint is left in the session");

  eq(alice.send_input(2, 7), "ACK accepted 2", "the other player keeps sending input");
  check(await_snapshot(alice, "2=7").find("2=7") != std::string::npos,
        "the other player keeps receiving snapshots");
  const std::string resumed = await_snapshot(bob_back, "SNAP ");
  starts_with(resumed, "SNAP ", "the returning player is back on the tick broadcast");
  check(bob_back.ticket().tick + 1 >= alice.ticket().tick, "the returning player resumes at the live tick");

  // Now the other player drops too: her own nonce still resumes her seat, so
  // one reconnect does not spend the other player's credential.
  const std::uint64_t alice_nonce = alice.ticket().nonce;
  alice.close();
  std::this_thread::sleep_for(std::chrono::milliseconds(120));

  poko::client::control::SessionClient alice_back;
  if (!connect(alice_back, ws.port(), "alice (reconnect)")) {
    loop.stop();
    return 1;
  }
  eq(alice_back.sign_in(poko::test_tokens::make_token("alice-fb")), "OK SIGNIN u-000000000001", "first player signs back in");
  starts_with(alice_back.reconnect(session, alice_nonce), "OK RECONNECT 1 1 ", "both players can resume");
  check(host->session_client_of(session, "u-000000000001") == alice_seat, "the first player keeps her seat");
  check(host->session_client_of(session, "u-000000000002") == bob_seat, "the second player keeps his seat");
  check(host->session_clients(session) == 2, "both resumed endpoints are distinct");

  eq(alice_back.send_leave(), "OK LEAVE", "first player leaves");
  eq(bob_back.send_leave(), "OK LEAVE", "returning player leaves");
  check(host->session_clients(session) == 0, "the session holds no endpoint after both leave");

  alice.close();
  alice_back.close();
  bob_back.close();
  loop.stop();
  ws.close_all();
  if (errors == 0) std::cout << "session_reconnect_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
