// OD-3 D2: the headless two-client acceptance proof — against a real
// process. The test spawns the actual pokox_host binary on loopback
// (--ws-port on a free port, a generated --secret), waits for the WebSocket
// listener, then drives two real SessionClient instances through the spec's
// two-client story: both sign in and join the same session; each writes
// only its own slot fields (D1 ownership, enforced by the spawned host over
// the wire); both observe both slots moving independently in the SNAP
// broadcasts; and client A's socket dies without a LEAVE — RECONNECT
// <session> <nonce> restores its seat and its state while client B keeps
// playing untouched.
//
// ctest hands the test the host binary path:
//   add_test(NAME pokox_two_client_e2e
//     COMMAND pokox_two_client_e2e $<TARGET_FILE:pokox_host>)
#include "poko/client/control/session_client.hpp"

#include "poko/net/tcp_socket.hpp"
#include "poko/net/ws_handshake.hpp"
#include "support/test_tokens.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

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

std::vector<std::string> words(const std::string& s) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && s[i] == ' ') ++i;
    const std::size_t b = i;
    while (i < s.size() && s[i] != ' ') ++i;
    if (i > b) out.push_back(s.substr(b, i - b));
  }
  return out;
}

// Field assertions match whole "id=value" tokens, never substrings, so
// "5=10" cannot confuse "15=101".
bool has_field(const std::string& snap, const std::string& id_eq_value) {
  for (const auto& w : words(snap))
    if (w == id_eq_value) return true;
  return false;
}

std::string random_hex(std::size_t bytes) {
  static const char* digits = "0123456789abcdef";
  std::random_device device;
  std::string out;
  for (std::size_t i = 0; i < bytes; ++i) {
    const auto byte = static_cast<std::uint8_t>(device());
    out.push_back(digits[byte >> 4]);
    out.push_back(digits[byte & 0xF]);
  }
  return out;
}

// The spawned host process, owned RAII. stdout/stderr go to a log file so a
// failed listen or a protocol surprise is diagnosable from the build dir.
#if defined(_WIN32)
struct HostProcess {
  PROCESS_INFORMATION proc_{};
  HANDLE log_ = nullptr;
  bool up = false;

  ~HostProcess() { stop(); }

  bool spawn(const std::string& exe, const std::vector<std::string>& args, const std::string& log) {
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    log_ = CreateFileA(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (log_ == INVALID_HANDLE_VALUE) return false;
    std::string cmd = "\"" + exe + "\"";
    for (const auto& a : args) cmd += " \"" + a + "\"";
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = log_;
    si.hStdError = log_;
    return up = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                               CREATE_NO_WINDOW, nullptr, nullptr, &si, &proc_) != 0;
  }

  bool running() {
    if (!up) return false;
    return WaitForSingleObject(proc_.hProcess, 0) == WAIT_TIMEOUT;
  }

  void stop() {
    if (up) {
      TerminateProcess(proc_.hProcess, 0);
      WaitForSingleObject(proc_.hProcess, 5000);
      CloseHandle(proc_.hThread);
      CloseHandle(proc_.hProcess);
    }
    if (log_ != nullptr && log_ != INVALID_HANDLE_VALUE) CloseHandle(log_);
    log_ = nullptr;
    up = false;
  }
};
#else
struct HostProcess {
  pid_t pid_ = -1;
  bool up = false;

  ~HostProcess() { stop(); }

  bool spawn(const std::string& exe, const std::vector<std::string>& args, const std::string& log) {
    const pid_t pid = ::fork();
    if (pid < 0) return false;
    if (pid == 0) {
      if (FILE* f = std::fopen(log.c_str(), "w")) {
        (void)dup2(fileno(f), STDOUT_FILENO);
        (void)dup2(fileno(f), STDERR_FILENO);
        std::fclose(f);
      }
      std::vector<char*> argv;
      argv.push_back(const_cast<char*>(exe.c_str()));
      for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
      argv.push_back(nullptr);
      execv(exe.c_str(), argv.data());
      _exit(127); // only reached when the exec itself failed
    }
    pid_ = pid;
    return up = true;
  }

  bool running() {
    if (!up) return false;
    int status = 0;
    if (::waitpid(pid_, &status, WNOHANG) == 0) return true;
    up = false;
    return false;
  }

  void stop() {
    if (up && pid_ > 0) {
      ::kill(pid_, SIGKILL);
      int status = 0;
      ::waitpid(pid_, &status, 0);
    }
    pid_ = -1;
    up = false;
  }
};
#endif

// --ws-port 0 disables the listener, so the test asks the OS for an
// ephemeral port and hands the real number to the host. The probe releases
// the port before the spawn; if something else takes it in that window, the
// caller's retry loop picks a fresh one.
std::uint16_t pick_free_port() {
  poko::net::TcpListener probe;
  probe.listen(0);
  return probe.local_port();
}

// Connects a throwaway socket until the host's WebSocket listener accepts,
// so the first real client never races the bind. Fails early when the host
// process died (port clash, bad secret).
bool wait_for_listener(std::uint16_t port, HostProcess& host) {
  for (int i = 0; i < 100; ++i) {
    if (!host.running()) return false;
    try {
      auto probe = poko::net::tcp_connect("127.0.0.1", port, 200);
      probe.close();
      return true;
    } catch (const std::exception&) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  return false;
}

// P3 D1: a minimal raw WebSocket client for the chat exchange. Chat-only
// peers sign in and WATCH but never JOIN, so they never hold a frame key -
// SessionClient, built around the JOIN ticket, is the wrong shape for them.
struct RawWsClient {
  poko::net::TcpSocket sock;
  std::string in;
  std::uint32_t mask = 0x51ED270Bu;

  bool connect(std::uint16_t port) {
    try {
      sock = poko::net::tcp_connect("127.0.0.1", port, 5000);
    } catch (const std::exception&) {
      return false;
    }
    const std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
    const std::string request = poko::net::ws_build_request("127.0.0.1", port, key);
    try {
      sock.write_all(reinterpret_cast<const std::uint8_t*>(request.data()), request.size(), 5000);
    } catch (const std::exception&) {
      return false;
    }
    std::string head;
    std::uint8_t buf[1024];
    while (head.find("\r\n\r\n") == std::string::npos) {
      if (sock.wait_readable(5000) <= 0) return false;
      const auto r = sock.read_some(buf, sizeof(buf));
      if (r.bytes > 0) head.append(reinterpret_cast<const char*>(buf), r.bytes);
      else if (!r.would_block) return false;
    }
    std::string error;
    return poko::net::ws_validate_response(head, key, error);
  }

  void send(const std::string& text) {
    const std::vector<std::uint8_t> payload(text.begin(), text.end());
    const auto frame = poko::net::ws_encode_client(payload, mask);
    sock.write_all(frame.data(), frame.size());
  }

  // Sends `text`, then reads frames until a payload line starting with
  // `prefix` arrives (skipping PRESENCE and other pushes). Returns the
  // matched line, or "" on timeout.
  std::string transact(const std::string& text, const std::string& prefix, int timeout_ms) {
    send(text);
    return wait_for(prefix, timeout_ms);
  }

  std::string wait_for(const std::string& prefix, int timeout_ms) {
    std::uint8_t buf[4096];
    int waited = 0;
    while (waited < timeout_ms) {
      for (;;) {
        if (in.empty()) break;
        const auto* raw = reinterpret_cast<const std::uint8_t*>(in.data());
        const std::size_t size = poko::net::ws_frame_size(raw, in.size(), nullptr);
        if (size == 0) break;
        std::size_t consumed = 0;
        const auto decoded = poko::net::ws_decode(raw, size, &consumed);
        in.erase(0, size);
        if (!decoded.ok) continue;
        const std::string line(decoded.payload.begin(), decoded.payload.end());
        if (line.rfind(prefix, 0) == 0) return line;
      }
      if (sock.wait_readable(20) > 0) {
        const auto r = sock.read_some(buf, sizeof(buf));
        if (r.bytes > 0) in.append(reinterpret_cast<const char*>(buf), r.bytes);
        else if (!r.would_block) return {};
      }
      waited += 20;
    }
    return {};
  }
};

std::string await_snapshot(poko::client::control::SessionClient& client, const std::string& needle) {
  std::string snap;
  for (int i = 0; i < 60; ++i) {
    snap = client.poll(50);
    if (!snap.empty() && has_field(snap, needle)) return snap;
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

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: pokox_two_client_e2e <path-to-pokox-host>\n";
    return 2;
  }
  const std::string host_exe = argv[1];
  const std::string host_log = "pokox_two_client_e2e_host.log";

  // OD-1 D1: SIGNIN is verified tokens now, so the spawned host verifies
  // against the test issuer's public key (handed over as a metadata file in
  // Google's document shape) and the clients sign with the matching embedded
  // keypair. This test is only built under POKO_WITH_OPENSSL.
  const std::string certs_path =
      (std::filesystem::temp_directory_path() /
       ("pokox_e2e_certs_" + random_hex(8) + ".json")).string();
  {
    std::ofstream certs(certs_path, std::ios::binary);
    certs << poko::test_tokens::test_certs_json();
    certs.close();
    if (!certs) {
      std::cerr << "FAIL: could not write the test cert metadata file\n";
      return 1;
    }
  }

  // The spawned host verifies against its real wall clock (main.cpp injects
  // the system clock), so the tokens are minted with real unix time — only
  // the in-process unit tests can anchor to the deterministic kTestNow.
  const auto real_now =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
          .count();
  const auto e2e_token = [&](const std::string& sub) {
    return poko::test_tokens::make_rsa_token(sub, poko::test_tokens::kTestProject, real_now - 60, real_now + 3600);
  };

  HostProcess host;
  std::uint16_t port = 0;
  for (int attempt = 0; attempt < 5 && port == 0; ++attempt) {
    const auto candidate = pick_free_port();
    if (!host.spawn(host_exe,
                    {"--ws-port", std::to_string(candidate), "--port", "0",
                     "--secret", random_hex(32), "--slots", "2",
                     "--firebase-project", poko::test_tokens::kTestProject,
                     "--firebase-certs", certs_path},
                    host_log)) {
      std::cerr << "FAIL: could not spawn " << host_exe << "\n";
      return 1;
    }
    if (wait_for_listener(candidate, host)) {
      port = candidate;
      break;
    }
    std::cerr << "host did not listen on " << candidate << " (attempt " << attempt + 1
              << ", see " << host_log << "), retrying\n";
    host.stop();
  }
  if (port == 0) {
    std::cerr << "FAIL: pokox_host never started listening\n";
    return 1;
  }
  check(host.running(), "the host process is up before the clients connect");

  poko::client::control::SessionClient alice;
  poko::client::control::SessionClient bob;
  if (!connect(alice, port, "alice") || !connect(bob, port, "bob")) {
    host.stop();
    return 1;
  }
  eq(alice.sign_in(e2e_token("alice-fb")), "OK SIGNIN u-000000000001",
     "first client signs in to the spawned host");
  eq(bob.sign_in(e2e_token("bob-fb")), "OK SIGNIN u-000000000002", "second client signs in");
  starts_with(alice.join("d2-e2e-a"), "OK JOIN ", "first client joins");
  starts_with(bob.join("d2-e2e-b"), "OK JOIN ", "second client joins");
  check(alice.ticket().session_id != 0 && alice.ticket().session_id == bob.ticket().session_id,
        "both clients share one session");
  check(alice.ticket().nonce != bob.ticket().nonce, "per-client nonces differ");

  // Each seat writes its own per-player fields: the first joiner owns p1_*
  // (ids 5-8), the second p2_* (ids 9-12). The spawned host enforces D1
  // ownership over the wire exactly like the in-process unit test does.
  eq(alice.send_input(5, 10), "ACK accepted 5", "seat 1 writes p1_x over the wire");
  eq(alice.send_input(7, -90), "ACK accepted 7", "seat 1 writes p1_yaw");
  eq(bob.send_input(9, 20), "ACK accepted 9", "seat 2 writes p2_x");
  eq(bob.send_input(5, 99), "ACK discarded 5", "seat 2 cannot write seat 1's p1_x");

  // Both clients observe both slots moving independently in the broadcasts.
  const auto seen_by_alice = await_snapshot(alice, "9=20");
  check(has_field(seen_by_alice, "5=10") && has_field(seen_by_alice, "9=20"),
        "alice's snapshot carries both slots' accepted values");
  const auto seen_by_bob = await_snapshot(bob, "5=10");
  check(has_field(seen_by_bob, "5=10") && has_field(seen_by_bob, "9=20"),
        "bob's snapshot carries both slots' accepted values");

  // Alice's socket dies without a LEAVE. She comes back on a fresh
  // connection with the session id and the one-use nonce she kept.
  const auto session = alice.ticket().session_id;
  const auto nonce = alice.ticket().nonce;
  alice.close();
  std::this_thread::sleep_for(std::chrono::milliseconds(300)); // the host notices the dead socket

  poko::client::control::SessionClient alice_back;
  if (!connect(alice_back, port, "alice (reconnect)")) {
    bob.close();
    host.stop();
    return 1;
  }
  eq(alice_back.sign_in(e2e_token("alice-fb")), "OK SIGNIN u-000000000001",
     "returning client signs in");
  starts_with(alice_back.reconnect(session, nonce),
              "OK RECONNECT " + std::to_string(session) + " ",
              "reconnect restores the seat from (session, nonce)");
  check(alice_back.joined() && !alice_back.ticket().frame_key.empty(),
        "reconnect hands back a usable ticket");
  check(alice_back.ticket().nonce != nonce, "reconnect rotated the credential");

  // Bob kept playing the whole time, and the returning client's slot state
  // (its score) survived the disconnect.
  eq(bob.send_input(9, 44), "ACK accepted 9", "the other player keeps sending input");
  eq(alice_back.send_input(5, 33), "ACK accepted 5", "the reconnected client writes its slot fields again");
  const auto resumed = await_snapshot(alice_back, "5=33");
  check(has_field(resumed, "5=33") && has_field(resumed, "9=44"),
        "the resumed snapshot carries the recovered state and the live peer's moves");
  check(has_field(await_snapshot(bob, "5=33"), "5=33"),
        "the live peer sees the recovered client's writes again");

  // P3 D1: a real WebSocket chat exchange between two chat-only clients.
  // They sign in and WATCH but never JOIN, so chat never occupies a
  // matchmaker slot; the host attributes each relay to the sender's uid.
  RawWsClient chat_a;
  RawWsClient chat_b;
  check(chat_a.connect(port), "chat client A completed the websocket upgrade");
  check(chat_b.connect(port), "chat client B completed the websocket upgrade");
  eq(chat_a.transact("SIGNIN " + e2e_token("chat-a-fb"), "OK SIGNIN u-000000000003", 4000),
     "OK SIGNIN u-000000000003", "chat client A signs in");
  eq(chat_b.transact("SIGNIN " + e2e_token("chat-b-fb"), "OK SIGNIN u-000000000004", 4000),
     "OK SIGNIN u-000000000004", "chat client B signs in");
  eq(chat_a.transact("WATCH", "OK WATCH", 4000), "OK WATCH", "chat client A watches");
  eq(chat_b.transact("WATCH", "OK WATCH", 4000), "OK WATCH", "chat client B watches");

  eq(chat_b.transact("CHAT hello from chat-b", "OK CHAT", 4000), "OK CHAT",
     "chat client B's message accepted");
  const std::string relay = "CHAT u-000000000004 hello from chat-b";
  check(!chat_a.wait_for(relay, 5000).empty(),
        "client A received client B's chat over the wire");
  check(!chat_b.wait_for(relay, 5000).empty(),
        "the relay is lobby-wide: the sender sees its own message too");
  eq(chat_a.transact("CHAT hi back", "OK CHAT", 4000), "OK CHAT", "client A's reply accepted");
  check(!chat_b.wait_for("CHAT u-000000000003 hi back", 5000).empty(),
        "client B received client A's chat: bidirectional");

  chat_a.sock.close();
  chat_b.sock.close();

  check(host.running(), "the host process survived the whole session");

  eq(alice_back.send_leave(), "OK LEAVE", "recovered client leaves");
  eq(bob.send_leave(), "OK LEAVE", "live client leaves");
  alice_back.close();
  bob.close();
  host.stop();
  if (errors == 0) std::cout << "two_client_e2e: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
