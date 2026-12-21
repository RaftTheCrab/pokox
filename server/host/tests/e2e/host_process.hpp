// P6 D2: process-level helpers shared by the host e2e binaries. Extracted
// from two_client_e2e.cpp when the load bot fleet (backend/tests/load/)
// needed to spawn and supervise real pokox_host processes too. The spawned
// host is owned RAII; stdout/stderr go to a log file so a failed listen or a
// protocol surprise is diagnosable from the build dir.
#ifndef POKO_HOST_TESTS_E2E_HOST_PROCESS_HPP
#define POKO_HOST_TESTS_E2E_HOST_PROCESS_HPP

#include "poko/net/tcp_socket.hpp"

#include <chrono>
#include <cstdint>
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

namespace poko::e2e {

// The spawned host process, owned RAII.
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

// --ws-port 0 disables the listener, so the caller asks the OS for an
// ephemeral port and hands the real number to the host. The probe releases
// the port before the spawn; if something else takes it in that window, the
// caller's retry loop picks a fresh one.
inline std::uint16_t pick_free_port() {
  poko::net::TcpListener probe;
  probe.listen(0);
  return probe.local_port();
}

// Connects a throwaway socket until the host's WebSocket listener accepts,
// so the first real client never races the bind. Fails early when the host
// process died (port clash, bad secret).
inline bool wait_for_listener(std::uint16_t port, HostProcess& host) {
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

} // namespace poko::e2e

#endif
