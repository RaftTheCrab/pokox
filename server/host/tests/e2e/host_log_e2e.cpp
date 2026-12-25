// P6 D1: the host's own logging under load, against a real process. The
// spawned pokox_host (UDP only, one-second stats snapshot) is flooded with
// datagrams; the log must show the per-datagram print is gone (no payload
// echoed, no "peer payload -> reply" line), the structured datagram lines
// obey their per-second budget with a drop summary when the interval rolls,
// and the periodic snapshot line carries the expected shape.
//
// ctest hands the test the host binary path:
//   add_test(NAME pokox_host_log_e2e
//     COMMAND pokox_host_log_e2e $<TARGET_FILE:pokox_host>)
#include "poko/net/udp_echo.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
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

// The spawned host process, owned RAII; stdout/stderr land in a log file the
// test reads back (the same pattern two_client_e2e uses).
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

std::uint16_t pick_free_port() {
  poko::net::UdpSocket probe;
  probe.open();
  probe.bind(0);
  const auto port = probe.bound_port();
  probe.close();
  return port;
}

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t b = 0;
  while (b < text.size()) {
    auto e = text.find('\n', b);
    if (e == std::string::npos) e = text.size();
    lines.push_back(text.substr(b, e - b));
    b = e + 1;
  }
  return lines;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: pokox_host_log_e2e <path-to-pokox-host>\n";
    return 2;
  }
  const std::string host_exe = argv[1];
  const std::string host_log = "pokox_host_log_e2e_host.log";

  const std::uint16_t udp_port = pick_free_port();
  HostProcess host;
  check(host.spawn(host_exe,
                   {"--port", std::to_string(udp_port), "--ws-port", "0", "--secret",
                    "log-e2e-secret", "--slots", "1", "--standalone", "--stats-interval-sec", "1"},
                   host_log),
        "the host process spawned");
  // Let it boot, banner included.
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  check(host.running(), "the host is up before the flood");

  // The flood: far over the 64-line budget inside one second. PING is a
  // well-formed datagram the host answers, so the old print would have
  // written one line per packet (payload echoed).
  {
    poko::net::UdpSocket flood;
    flood.open();
    const std::vector<std::uint8_t> ping{'P', 'I', 'N', 'G'};
    for (int i = 0; i < 2000; ++i) flood.send_to("127.0.0.1", udp_port, ping);
  }
  // Two full snapshot intervals, so the drop summary and at least two
  // snapshot lines are flushed before the log is read.
  std::this_thread::sleep_for(std::chrono::milliseconds(2300));
  check(host.running(), "the host survived the flood");
  host.stop();

  const auto log = read_file(host_log);
  const auto lines = lines_of(log);

  // 1. The per-datagram print is gone: never the "<peer> <payload> -> <reply>"
  //    shape, and never the payload content on any line.
  for (const auto& line : lines) {
    check(line.find(" -> ") == std::string::npos, "no per-datagram 'peer payload -> reply' line");
    check(line.find("PING") == std::string::npos, "no log line echoes the datagram payload");
  }

  // 2. Structured datagram lines obey the budget (64/interval; allow a few
  //    intervals' worth of slack in case the flood spanned a roll) and the
  //    overflow is summarized.
  std::size_t datagram_lines = 0;
  std::size_t drop_summaries = 0;
  std::size_t stats_lines = 0;
  for (const auto& line : lines) {
    if (line.rfind("datagram from=", 0) == 0) ++datagram_lines;
    if (line.rfind("datagram: dropped ", 0) == 0) ++drop_summaries;
    if (line.rfind("stats ", 0) == 0) ++stats_lines;
  }
  check(datagram_lines > 0, "the structured datagram line exists");
  check(datagram_lines <= 200, "the datagram lines obey their per-second budget under flood");
  check(drop_summaries >= 1, "the overflow is summarized (2000 pings over a 64-line budget)");

  // 3. The periodic snapshot line: expected shape, real live counts.
  check(stats_lines >= 1, "the periodic stats snapshot line is emitted");
  std::size_t good_shape = 0;
  for (const auto& line : lines) {
    if (line.rfind("stats ", 0) != 0) continue;
    const bool has = line.find("tick_ms_hist=") != std::string::npos &&
                     line.find(" ticks=") != std::string::npos &&
                     line.find(" joins=") != std::string::npos &&
                     line.find(" leaves=") != std::string::npos &&
                     line.find(" err_malformed=") != std::string::npos &&
                     line.find(" err_unauthenticated=") != std::string::npos &&
                     line.find(" err_sign_in=") != std::string::npos &&
                     line.find(" err_rejected=") != std::string::npos &&
                     line.find(" ccu=") != std::string::npos &&
                     line.find(" sessions=") != std::string::npos &&
                     line.find(" peers=") != std::string::npos;
    if (has) ++good_shape;
  }
  check(good_shape >= 1, "the snapshot line carries every expected key");

  if (errors == 0) std::cout << "host_log_e2e: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
