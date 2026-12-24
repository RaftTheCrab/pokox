// D1 profiling adaptation of tools/archive/2026-12-od8-diagnostics/soak_probe.cpp
// (commit-pinned original kept untouched). Only change: SIGNIN now mints the
// repo's published test RSA keypair token via poko::test_tokens, because the
// host verifies Firebase ID tokens since OD-1 D1. Churn shape is identical.
// Usage: soak_probe <ws_port> <join_cycles> <reconnect_cycles> <steady_seconds> <reconnect_gap_ms>
#include "poko/client/control/session_client.hpp"
#include "test_tokens.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

using poko::client::control::SessionClient;
using Clock = std::chrono::steady_clock;

namespace {
int errors = 0;
void fail(const std::string& what) {
  ++errors;
  if (errors <= 40) std::cerr << "FAIL " << what << "\n";
}
bool starts(const std::string& got, const std::string& want) { return got.rfind(want, 0) == 0; }
bool snap_with(SessionClient& c, const std::string& needle, int tries = 80) {
  for (int i = 0; i < tries; ++i) {
    const std::string s = c.poll(100);
    if (!s.empty() && s.find(needle) != std::string::npos) return true;
  }
  return false;
}
long long ms_since(Clock::time_point t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
}
// 1..30000 keeps the value valid for a 16-bit signed field.
long long in_range(long long i) { return 1 + (i % 30000); }
}

int main(int argc, char** argv) {
  const std::uint16_t port = argc > 1 ? static_cast<std::uint16_t>(std::stoul(argv[1])) : 18778;
  const int join_cycles = argc > 2 ? std::stoi(argv[2]) : 100;
  const int reconnect_cycles = argc > 3 ? std::stoi(argv[3]) : 100;
  const int steady_seconds = argc > 4 ? std::stoi(argv[4]) : 60;
  const int gap_ms = argc > 5 ? std::stoi(argv[5]) : 50;
  const auto t_all = Clock::now();

  // The host verifies against its real wall clock; mint tokens with real unix time.
  const auto real_now =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
          .count();
  const std::int64_t token_now = real_now - 60;
  const std::int64_t token_exp = real_now + 3600 * 4;
  auto mint = [&](const std::string& sub) {
    return poko::test_tokens::make_rsa_token(sub, poko::test_tokens::kTestProject, token_now, token_exp);
  };

  // Phase 1: repeated connect / sign-in / join / leave on a fresh socket each time.
  int join_ok = 0;
  const auto t1 = Clock::now();
  for (int i = 0; i < join_cycles; ++i) {
    try {
      SessionClient c;
      c.connect("127.0.0.1", port, 5000);
      const std::string s = c.sign_in(mint("soak-j-" + std::to_string(i)));
      if (!starts(s, "OK SIGNIN ")) { fail("join cycle " + std::to_string(i) + " signin got=[" + s + "]"); c.close(); continue; }
      const std::string j = c.join("soak-req-" + std::to_string(i));
      if (!starts(j, "OK JOIN ")) { fail("join cycle " + std::to_string(i) + " join got=[" + j + "]"); c.close(); continue; }
      const std::string l = c.send_leave();
      if (l != "OK LEAVE") { fail("join cycle " + std::to_string(i) + " leave got=[" + l + "]"); c.close(); continue; }
      c.close();
      ++join_ok;
    } catch (const std::exception& e) {
      fail("join cycle " + std::to_string(i) + " exception: " + e.what());
    }
  }
  std::cout << "PHASE1 join_leave ok=" << join_ok << "/" << join_cycles << " ms=" << ms_since(t1) << "\n";

  // Phase 2: A stays; B is dropped abruptly and reconnects each cycle, then must
  // see the value A wrote while B was away. B's old ticket is kept until a
  // reconnect succeeds, so one failure cannot cascade. B's token is minted once
  // and reused, matching the fleet's per-bot token reuse.
  int rc_ok = 0, nonce_same = 0, first_fail_cycle = -1;
  const auto t2 = Clock::now();
  try {
    SessionClient a;
    a.connect("127.0.0.1", port, 5000);
    if (!starts(a.sign_in(mint("soak-a")), "OK SIGNIN ")) fail("phase2 A signin");
    const std::string aj = a.join("soak-a-req");
    if (!starts(aj, "OK JOIN ")) fail("phase2 A join got=[" + aj + "]");

    const std::string token_b = mint("soak-b");
    auto b = std::make_unique<SessionClient>();
    b->connect("127.0.0.1", port, 5000);
    if (!starts(b->sign_in(token_b), "OK SIGNIN ")) fail("phase2 B signin");
    const std::string bj = b->join("soak-b-req");
    if (!starts(bj, "OK JOIN ")) fail("phase2 B join got=[" + bj + "]");
    auto session = b->ticket().session_id;
    auto nonce = b->ticket().nonce;

    for (int i = 0; i < reconnect_cycles; ++i) {
      b->close();
      std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
      const long long value = in_range(i);
      const std::string ack = a.send_input(2, value);
      if (!starts(ack, "ACK accepted")) fail("reconnect cycle " + std::to_string(i) + " A input got=[" + ack + "]");
      auto nb = std::make_unique<SessionClient>();
      nb->connect("127.0.0.1", port, 5000);
      if (!starts(nb->sign_in(token_b), "OK SIGNIN ")) { fail("reconnect cycle " + std::to_string(i) + " signin"); break; }
      const std::string r = nb->reconnect(session, nonce);
      if (!starts(r, "OK RECONNECT ")) {
        if (first_fail_cycle < 0) first_fail_cycle = i;
        fail("reconnect cycle " + std::to_string(i) + " got=[" + r + "] session=" + std::to_string(session) +
             " nonce=" + std::to_string(nonce));
        break; // B has no valid credential left; further cycles would only cascade
      }
      if (nb->ticket().nonce == nonce) ++nonce_same;
      session = nb->ticket().session_id;
      nonce = nb->ticket().nonce;
      b = std::move(nb);
      if (!snap_with(*b, "2=" + std::to_string(value))) { fail("reconnect cycle " + std::to_string(i) + " resync missed value"); continue; }
      ++rc_ok;
    }
    std::cout << "PHASE2 reconnect gap_ms=" << gap_ms << " ok=" << rc_ok << "/" << reconnect_cycles
              << " nonce_unchanged_after_reconnect=" << nonce_same
              << " first_failed_cycle=" << first_fail_cycle << " ms=" << ms_since(t2) << "\n";

    // Phase 3: steady two-client play. A writes once a second; B must see every write.
    int steady_ok = 0, steady_total = 0;
    long long worst_ms = 0;
    const auto t3 = Clock::now();
    while (steady_seconds > 0 && first_fail_cycle < 0 && ms_since(t3) < static_cast<long long>(steady_seconds) * 1000) {
      const long long value = in_range(steady_total);
      ++steady_total;
      const auto ts = Clock::now();
      const std::string ack = a.send_input(1, value);
      if (!starts(ack, "ACK accepted")) { fail("steady " + std::to_string(steady_total) + " A input got=[" + ack + "]"); continue; }
      if (!snap_with(*b, "1=" + std::to_string(value))) { fail("steady " + std::to_string(steady_total) + " B missed value"); continue; }
      const long long took = ms_since(ts);
      if (took > worst_ms) worst_ms = took;
      ++steady_ok;
      a.poll(10);
      const long long rest = 1000 - took;
      if (rest > 0) std::this_thread::sleep_for(std::chrono::milliseconds(rest));
    }
    std::cout << "PHASE3 steady ok=" << steady_ok << "/" << steady_total << " seconds=" << steady_seconds
              << " worst_propagation_ms=" << worst_ms << "\n";

    if (a.send_leave() != "OK LEAVE") fail("A final leave");
    if (b->joined() && b->send_leave() != "OK LEAVE") fail("B final leave");
    a.close(); b->close();
  } catch (const std::exception& e) {
    fail(std::string("phase2/3 exception: ") + e.what());
  }

  std::cout << "SOAK errors=" << errors << " total_ms=" << ms_since(t_all) << "\n";
  return errors == 0 ? 0 : 1;
}
