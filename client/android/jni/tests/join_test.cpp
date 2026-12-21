// OD-2 D1: the join surface of the JNI bridge, driven against a real
// in-process host (HostServer + WsHost, the session_client_test shape). The
// test starts a join through the bridge's exported nativeJoinStart, watches
// the status progression, checks the packed ticket string, sends one framed
// input, and closes back to idle.
//
// The join thread inside the bridge runs the real blocking connect → sign-in
// → join against the loopback listener — exactly what the phone will do.
#include "poko/android/poko_jni_bridge.hpp"

#include "poko/client/control/session_client.hpp"
#include "poko/host/ws_host.hpp"

#include "support/test_tokens.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::puts(what);
    ++failures;
  }
}

// The in-process host: one thread servicing sockets and stepping ticks, the
// way main.cpp and session_client_test do it.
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

std::unique_ptr<poko::host::HostServer> make_host() {
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1;
  cfg.ticket_secret = "demo-secret";
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "demo schema parses");
  auto host = std::make_unique<poko::host::HostServer>(std::move(cfg), 1);
  check(host->add_slot(1, 0), "slot registered");
  return host;
}

// Waits until the bridge reports `want` (or failed), bounded by `timeout_ms`.
std::int32_t await_status(jlong handle, std::int32_t want, int timeout_ms) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    const std::int32_t status =
        Java_com_poko_client_PokoNativeBridge_nativeJoinStatus(nullptr, nullptr, handle);
    if (status == want || status == poko::android::kJoinStatusFailed) return status;
    if (std::chrono::steady_clock::now() > deadline) return status;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

// The fallback jstring is an opaque pointer; the bridge reads it back with
// its own cast. The const_cast here is the test shim's seam, not production.
jstring jstr(const std::string& s) {
  return reinterpret_cast<jstring>(const_cast<char*>(s.c_str()));
}

// The 16-byte LE config the bridge's decoder expects (jni_handle_test's
// encoder): [abi_version:u32, width:u32, height:u32, dpi:f32].
void encode_config(std::uint8_t* out16) {
  const std::uint32_t abi = poko::android::kNativeAbiVersion;
  const std::uint32_t w = 1280;
  const std::uint32_t h = 720;
  const float dpi = 2.0f;
  std::memcpy(out16 + 0, &abi, 4);
  std::memcpy(out16 + 4, &w, 4);
  std::memcpy(out16 + 8, &h, 4);
  std::memcpy(out16 + 12, &dpi, 4);
}

}  // namespace

int main() {
  using namespace poko::android;

  auto host = make_host();
  poko::host::WsHost ws(*host, 0);  // ephemeral port
  ServerLoop loop{*host, ws};
  loop.start();

  // Bad input fails closed before any thread starts.
  const std::string not_ws = "http://127.0.0.1:1";
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
            nullptr, nullptr, 0, jstr(not_ws), jstr("tok"), jstr("req"), 500) == 0,
        "null handle must fail nativeJoinStart");
  std::uint8_t cfg_bytes[16];
  encode_config(cfg_bytes);
  const jlong handle = Java_com_poko_client_PokoNativeBridge_nativeCreate(
      nullptr, nullptr, reinterpret_cast<jbyteArray>(cfg_bytes));
  check(handle != 0, "engine handle created");
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
            nullptr, nullptr, handle, jstr(not_ws), jstr("tok"), jstr("req"), 500) == 0,
        "a non-ws:// endpoint must be refused");
  check(Java_com_poko_client_PokoNativeBridge_nativeLastError(nullptr, nullptr) ==
            kJniErrorInvalidConfig,
        "bad endpoint records kJniErrorInvalidConfig");
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinStatus(nullptr, nullptr, handle) ==
            kJoinStatusIdle,
        "refused start leaves the status idle");
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinTicket(nullptr, nullptr, handle) ==
            nullptr,
        "no ticket before a successful join");

  // The real join: loopback ws:// against the in-process host.
  const std::string endpoint = "ws://127.0.0.1:" + std::to_string(ws.port());
  const std::string token = poko::test_tokens::make_token("join-fb");
  const jlong started = Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
      nullptr, nullptr, handle, jstr(endpoint), jstr(token), jstr("od2-join-test"), 5000);
  check(started != 0, "nativeJoinStart accepts a valid loopback ws:// endpoint");

  // The thread may pass through connecting/signing_in/joining quickly; only
  // the final state is deterministic, so await joined (or failed).
  const std::int32_t status = await_status(handle, kJoinStatusJoined, 10000);
  check(status == kJoinStatusJoined, "the join reaches kJoinStatusJoined");

  const jstring packed_j =
      Java_com_poko_client_PokoNativeBridge_nativeJoinTicket(nullptr, nullptr, handle);
  check(packed_j != nullptr, "a joined handle returns a packed ticket");
  // Host-test path: the bridge hands back a pointer to its internal copy.
  const std::string packed(packed_j != nullptr ? reinterpret_cast<char*>(packed_j) : "");
  check(packed.rfind("1|1|", 0) == 0,
        "packed ticket starts session|slot (session 1, slot 1)");
  const int pipes = static_cast<int>(std::count(packed.begin(), packed.end(), '|'));
  check(pipes == 5, "packed ticket carries exactly six fields");
  std::vector<std::string> fields;
  std::size_t begin = 0;
  for (;;) {
    const std::size_t bar = packed.find('|', begin);
    fields.push_back(bar == std::string::npos ? packed.substr(begin)
                                              : packed.substr(begin, bar - begin));
    if (bar == std::string::npos) break;
    begin = bar + 1;
  }
  check(fields.size() == 6, "packed ticket parses into six fields");
  bool key_hex_ok = fields.size() == 6 && fields[4].size() == 32;
  for (std::size_t i = 0; key_hex_ok && i < fields[4].size(); ++i) {
    const char c = fields[4][i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) key_hex_ok = false;
  }
  check(key_hex_ok, "the frame key field is 32 lower-case hex chars");
  check(fields.size() == 6 && !fields[5].empty() &&
            fields[5].find_first_not_of("0123456789") == std::string::npos,
        "the tick field is numeric");

  // One framed input on the joined session.
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinSendInput(nullptr, nullptr, handle, 1, 42) ==
            JNI_TRUE,
        "framed input accepted on the joined session");

  // A second start while joined must be refused.
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
            nullptr, nullptr, handle, jstr(endpoint), jstr(token), jstr("od2-join-2"),
            5000) == 0,
        "a second start while joined is refused");

  // Close returns to idle and clears the ticket.
  Java_com_poko_client_PokoNativeBridge_nativeJoinClose(nullptr, nullptr, handle);
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinStatus(nullptr, nullptr, handle) ==
            kJoinStatusIdle,
        "close returns the handle to idle");
  check(Java_com_poko_client_PokoNativeBridge_nativeJoinTicket(nullptr, nullptr, handle) ==
            nullptr,
        "close clears the ticket");

  // Destroy after a close stays safe (double teardown of the join plane).
  Java_com_poko_client_PokoNativeBridge_nativeDestroy(nullptr, nullptr, handle);

  loop.stop();
  ws.close_all();

  if (failures > 0) {
    std::printf("FAIL: %d OD-2 JNI join check(s) failed\n", failures);
    return 1;
  }
  std::puts("OK: all OD-2 Android JNI join checks passed");
}
