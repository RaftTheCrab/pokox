// NET-01 acceptance: two real processes echo. The test re-executes itself as
// a second OS process (the echo server) and drives it from this one (the
// client) over the loopback: a datagram goes out and the exact bytes come
// back; oversized datagrams are rejected; a quiet socket times out with
// would_block. The child binds port 0 and hands its OS-assigned port back
// through a temp file, so a busy machine cannot turn this test red and no
// fixed port has to be probed with netstat or ss.
#include "poko/net/udp_echo.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace poko::net;
using Clock = std::chrono::steady_clock;

namespace {

std::filesystem::path port_handshake_path() {
  return std::filesystem::temp_directory_path() / "poko_net_udp_echo_port.txt";
}

unsigned long own_process_id() {
#ifdef _WIN32
  return static_cast<unsigned long>(::GetCurrentProcessId());
#else
  return static_cast<unsigned long>(::getpid());
#endif
}

struct EchoChild {
  std::uint16_t port = 0;
#ifdef _WIN32
  HANDLE process = nullptr;

  void kill() {
    if (!process) return;
    ::TerminateProcess(process, 0);
    ::WaitForSingleObject(process, 5000);
    ::CloseHandle(process);
    process = nullptr;
  }
#else
  pid_t pid = -1;

  void kill() {
    if (pid <= 0) return;
    ::kill(pid, SIGKILL);
    int status = 0;
    ::waitpid(pid, &status, 0);
    pid = -1;
  }
#endif

  ~EchoChild() { kill(); }
};

bool spawn_echo_child(const char* self, const std::filesystem::path& port_file, EchoChild& child) {
#ifdef _WIN32
  STARTUPINFOA si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::string cmdline = std::string("\"") + self + "\" --echo-server \"" + port_file.string() + "\"";
  if (!::CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
    return false;
  ::CloseHandle(pi.hThread);
  child.process = pi.hProcess;
  return true;
#else
  const pid_t pid = ::fork();
  if (pid < 0) return false;
  if (pid == 0) {
    ::execl(self, self, "--echo-server", port_file.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
  }
  child.pid = pid;
  return true;
#endif
}

// The child writes its bound port and pid as soon as it has them; the pid is
// what proves the echo endpoint is another process and not a thread in this
// one. Wait bounded, so a child that died before reporting fails the test
// instead of hanging it.
bool wait_for_handshake(const std::filesystem::path& port_file, std::uint16_t& port,
                        unsigned long& child_pid) {
  const auto deadline = Clock::now() + std::chrono::seconds(10);
  while (Clock::now() < deadline) {
    std::error_code ec;
    if (std::filesystem::exists(port_file, ec) && !ec) {
      std::ifstream in(port_file);
      unsigned value = 0;
      unsigned long pid = 0;
      if ((in >> value >> pid) && value != 0 && value <= 65535 && pid != 0) {
        port = static_cast<std::uint16_t>(value);
        child_pid = pid;
        return true;
      }
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

// The echo server process body: bind an OS-assigned port, report it, reply to
// every datagram. The parent normally kills us; the 20 s idle cutoff stops an
// orphaned child (crashed parent, a leaked process from a killed run) from
// living forever.
int run_echo_server(const std::filesystem::path& port_file) {
  try {
    UdpSocket server;
    server.open();
    server.bind(0);
    {
      std::ofstream out(port_file, std::ios::trunc);
      out << server.bound_port() << ' ' << own_process_id() << std::flush;
      if (!out) return 2;
    }
    auto last_activity = Clock::now();
    while (true) {
      RecvResult recv = server.receive(200);
      if (recv.error == SocketError::none && !recv.payload.empty()) {
        server.send_to(recv.sender_host, recv.sender_port, recv.payload);
        last_activity = Clock::now();
      }
      if (Clock::now() - last_activity > std::chrono::seconds(20)) break;
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "echo server error: " << e.what() << "\n";
    return 1;
  }
}

} // namespace

int main(int argc, char** argv) {
  const std::filesystem::path port_file = port_handshake_path();

  if (argc > 1 && std::string(argv[1]) == "--echo-server") return run_echo_server(port_file);

  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  std::error_code ec;
  std::filesystem::remove(port_file, ec);

  EchoChild child;
  unsigned long child_pid = 0;
  const bool spawned = spawn_echo_child(argc > 0 ? argv[0] : "poko_net_udp_echo_test", port_file, child);
  check(spawned, "second echo process spawned");
  if (!spawned || !wait_for_handshake(port_file, child.port, child_pid)) {
    check(false, "echo server reported its OS-assigned port and pid");
    return 1;
  }
  check(child.port != 0, "echo server socket bound to an OS-assigned port");
  check(child_pid != own_process_id(), "echo endpoint is a different process");

  UdpSocket client;
  client.open();
  const std::vector<std::uint8_t> payload{'p', 'o', 'k', 'o', '-', 'e', 'c', 'h', 'o'};
  for (int round = 0; round < 3; ++round) {
    client.send_to("127.0.0.1", child.port, payload);
    RecvResult reply = client.receive(2000);
    check(reply.error == SocketError::none, "echo reply arrived across two processes");
    check(reply.payload == payload, "echo bytes are exact");
  }

  // Oversized datagram rejected client-side before it touches the wire.
  bool oversized_rejected = false;
  try { client.send_to("127.0.0.1", child.port, std::vector<std::uint8_t>(kMaxDatagramBytes + 1, 0)); }
  catch (const std::exception&) { oversized_rejected = true; }
  check(oversized_rejected, ">1200-byte datagram rejected");

  // Quiet socket: nothing sent to us, receive times out.
  RecvResult quiet = client.receive(50);
  check(quiet.error == SocketError::would_block, "no data yields would_block");

  // Max-size (1200 bytes) datagram round-trips across the two processes.
  const std::vector<std::uint8_t> max_payload(kMaxDatagramBytes, 0xAB);
  client.send_to("127.0.0.1", child.port, max_payload);
  RecvResult max_reply = client.receive(2000);
  check(max_reply.error == SocketError::none && max_reply.payload == max_payload, "1200-byte datagram round-trips");

  child.kill();
  std::filesystem::remove(port_file, ec);

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "udp echo tests passed\n";
  return 0;
}
