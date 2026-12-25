#include "poko/foundation/cvar.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <sstream>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>  // O_CLOEXEC for the wakeup pipe
#include <netinet/in.h>
#include <poll.h>   // poll() for the interruptible accept wait
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace poko::foundation {
namespace {

std::string value_to_string(const CVarValue& v) {
  if (const auto* b = std::get_if<bool>(&v)) {
    return *b ? "true" : "false";
  }
  if (const auto* i = std::get_if<std::int64_t>(&v)) {
    return std::to_string(*i);
  }
  if (const auto* d = std::get_if<double>(&v)) {
    std::ostringstream oss;
    oss << *d;
    return oss.str();
  }
  return std::get<std::string>(v);
}

bool parse_bool(std::string_view sv, bool& out) noexcept {
  if (sv == "true" || sv == "1" || sv == "on") {
    out = true;
    return true;
  }
  if (sv == "false" || sv == "0" || sv == "off") {
    out = false;
    return true;
  }
  return false;
}

bool parse_i64(std::string_view sv, std::int64_t& out) noexcept {
  const char* begin = sv.data();
  const char* end = sv.data() + sv.size();
  const auto [ptr, ec] = std::from_chars(begin, end, out);
  return ec == std::errc{} && ptr == end;
}

bool parse_f64(std::string_view sv, double& out) noexcept {
  if (sv.empty()) return false;
  std::string tmp(sv);
  char* end = nullptr;
  out = std::strtod(tmp.c_str(), &end);
  return end == tmp.c_str() + tmp.size();
}

std::vector<std::string_view> tokenize_line(std::string_view line) {
  std::vector<std::string_view> tokens;
  std::size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t' ||
                               line[i] == '\r' || line[i] == '\n')) {
      ++i;
    }
    if (i >= line.size()) break;
    if (line[i] == '"') {
      ++i;
      const std::size_t start = i;
      while (i < line.size() && line[i] != '"') ++i;
      tokens.push_back(line.substr(start, i - start));
      if (i < line.size() && line[i] == '"') ++i;
    } else {
      const std::size_t start = i;
      while (i < line.size() && line[i] != ' ' && line[i] != '\t' &&
             line[i] != '\r' && line[i] != '\n') {
        ++i;
      }
      tokens.push_back(line.substr(start, i - start));
    }
  }
  return tokens;
}

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
void close_socket(SocketHandle s) {
  if (s != INVALID_SOCKET) closesocket(s);
}
bool set_socket_timeouts(SocketHandle s, int milliseconds) {
  const DWORD ms = static_cast<DWORD>(milliseconds);
  const bool recv_ok =
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&ms), sizeof(ms)) == 0;
  const bool send_ok =
      setsockopt(s, SOL_SOCKET, SO_SNDTIMEO,
                 reinterpret_cast<const char*>(&ms), sizeof(ms)) == 0;
  return recv_ok && send_ok;
}
void ensure_wsa() {
  static const bool initialized = [] {
    WSADATA wsa{};
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
  }();
  (void)initialized;
}
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
void close_socket(SocketHandle s) {
  if (s >= 0) close(s);
}
bool set_socket_timeouts(SocketHandle s, int milliseconds) {
  timeval tv{};
  tv.tv_sec = milliseconds / 1000;
  tv.tv_usec = (milliseconds % 1000) * 1000;
  const bool recv_ok = setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0;
  const bool send_ok = setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) == 0;
  return recv_ok && send_ok;
}
void ensure_wsa() {}
#endif

// A client that connects and never sends, or a console the engine never pumps,
// must not wedge the listener or the caller. Both waits are bounded by these.
constexpr int kSocketTimeoutMs = 2000;
constexpr int kPumpWaitMs = 2000;
// A console line is short; this only stops a peer growing the buffer forever.
constexpr std::size_t kMaxRequestBytes = 64 * 1024;

}  // namespace

Console::Console(bool shipping_mode) : shipping_mode_(shipping_mode) {}

bool Console::register_cvar(std::string name,
                            CVarValue initial,
                            CVarFlag flags,
                            std::string description) {
  if (name.empty()) return false;
  for (const auto& e : cvars_) {
    if (e.name == name) return false;
  }
  for (const auto& c : commands_) {
    if (c.name == name) return false;
  }
  cvars_.push_back(CVarEntry{std::move(name), std::move(initial), flags,
                             std::move(description)});
  return true;
}

bool Console::register_command(std::string name,
                               CommandHandler handler,
                               std::string description) {
  if (name.empty() || !handler) return false;
  for (const auto& c : commands_) {
    if (c.name == name) return false;
  }
  for (const auto& e : cvars_) {
    if (e.name == name) return false;
  }
  commands_.push_back(CommandEntry{std::move(name), std::move(handler),
                                   std::move(description)});
  return true;
}

CommandResult Console::set_cvar_string(std::string_view name,
                                       std::string_view value_text) {
  for (auto& e : cvars_) {
    if (e.name != name) continue;
    if (has_flag(e.flags, CVarFlag::read_only)) {
      return {false, "cvar is read-only"};
    }
    if (shipping_mode_ && has_flag(e.flags, CVarFlag::cheat)) {
      return {false, "cheat cvar disabled in shipping"};
    }
    const std::string old_str = value_to_string(e.value);
    if (std::holds_alternative<bool>(e.value)) {
      bool b = false;
      if (!parse_bool(value_text, b)) return {false, "invalid bool value"};
      e.value = b;
    } else if (std::holds_alternative<std::int64_t>(e.value)) {
      std::int64_t v = 0;
      if (!parse_i64(value_text, v)) return {false, "invalid int value"};
      e.value = v;
    } else if (std::holds_alternative<double>(e.value)) {
      double d = 0.0;
      if (!parse_f64(value_text, d)) return {false, "invalid float value"};
      e.value = d;
    } else {
      e.value = std::string(value_text);
    }
    std::string new_str = value_to_string(e.value);
    change_log_.push_back(CVarChangeRecord{e.name, old_str, new_str});
    return {true, new_str};
  }
  return {false, "unknown cvar"};
}

std::optional<CVarValue> Console::get_cvar(std::string_view name) const {
  for (const auto& e : cvars_) {
    if (e.name == name) return e.value;
  }
  return std::nullopt;
}

std::optional<std::string> Console::format_cvar(std::string_view name) const {
  for (const auto& e : cvars_) {
    if (e.name == name) return value_to_string(e.value);
  }
  return std::nullopt;
}

CommandResult Console::execute(std::string_view line) {
  const std::vector<std::string_view> tokens = tokenize_line(line);
  if (tokens.empty()) return {true, ""};

  const std::string_view head = tokens[0];
  if (head == "set") {
    if (tokens.size() != 3) return {false, "usage: set <cvar> <value>"};
    return set_cvar_string(tokens[1], tokens[2]);
  }
  if (head == "get") {
    if (tokens.size() != 2) return {false, "usage: get <cvar>"};
    const auto val = format_cvar(tokens[1]);
    if (!val.has_value()) return {false, "unknown cvar"};
    return {true, *val};
  }

  for (const auto& c : commands_) {
    if (c.name == head) {
      std::vector<std::string_view> args(tokens.begin() + 1, tokens.end());
      return c.handler(args);
    }
  }
  for (const auto& e : cvars_) {
    if (e.name == head) {
      if (tokens.size() == 1) return {true, value_to_string(e.value)};
      if (tokens.size() == 2) return set_cvar_string(head, tokens[1]);
      return {false, "too many arguments for cvar"};
    }
  }
  return {false, "unknown command"};
}

std::future<CommandResult> Console::enqueue(std::string line) {
  PendingCommand pending{std::move(line), std::promise<CommandResult>()};
  std::future<CommandResult> result = pending.done.get_future();
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    queue_.push_back(std::move(pending));
  }
  return result;
}

std::size_t Console::pump() {
  std::vector<PendingCommand> batch;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    batch.swap(queue_);
  }
  for (auto& pending : batch) {
    pending.done.set_value(execute(pending.line));
  }
  return batch.size();
}

std::size_t Console::pending_count() const {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  return queue_.size();
}

std::vector<std::string> Console::autocomplete(std::string_view prefix) const {
  std::vector<std::string> matches;
  for (const auto& c : commands_) {
    if (c.name.starts_with(prefix)) matches.push_back(c.name);
  }
  for (const auto& e : cvars_) {
    if (e.name.starts_with(prefix)) matches.push_back(e.name);
  }
  std::sort(matches.begin(), matches.end());
  return matches;
}

struct LocalConsoleServer::Impl {
  SocketHandle listen_sock = kInvalidSocket;
  std::atomic<bool> stop_requested{false};
  std::thread thread;
#ifndef _WIN32
  // Closing a socket does NOT wake another thread already blocked in accept()
  // on Linux; that thread stays parked and the join() in stop() never returns.
  // (Winsock does unblock the call, which is why this only bites on POSIX.)
  // So the accept wait goes through select() on the listener plus this pipe,
  // and stop() writes a byte to wake it.
  int wake_read = -1;
  int wake_write = -1;
#endif
};

LocalConsoleServer::LocalConsoleServer(Console& console)
    : console_(console), impl_(new Impl()) {
  ensure_wsa();
}

LocalConsoleServer::~LocalConsoleServer() {
  stop();
  delete impl_;
  impl_ = nullptr;
}

bool LocalConsoleServer::start(std::uint16_t port) {
  if (running_) return false;
  SocketHandle s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == kInvalidSocket) return false;

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

  if (bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
      listen(s, 4) != 0) {
    close_socket(s);
    return false;
  }

  sockaddr_in bound{};
#ifdef _WIN32
  int bound_len = sizeof(bound);
#else
  socklen_t bound_len = sizeof(bound);
#endif
  if (getsockname(s, reinterpret_cast<sockaddr*>(&bound), &bound_len) != 0) {
    close_socket(s);
    return false;
  }

  port_ = ntohs(bound.sin_port);
  impl_->listen_sock = s;
  impl_->stop_requested = false;
#ifndef _WIN32
  int wake[2] = {-1, -1};
  // O_CLOEXEC: the engine spawns tools, and an inherited read end would keep
  // this pipe alive in the child.
  if (pipe2(wake, O_CLOEXEC) != 0) {
    close_socket(s);
    impl_->listen_sock = kInvalidSocket;
    return false;
  }
  impl_->wake_read = wake[0];
  impl_->wake_write = wake[1];
#endif
  running_ = true;

  // std::thread construction can throw (EAGAIN under thread exhaustion); the
  // listener and the pipe would leak if it did.
  try {
  impl_->thread = std::thread([this] {
    while (!impl_->stop_requested.load()) {
#ifndef _WIN32
      // Wait on the listener and the wakeup pipe together so stop() can end
      // this thread; a bare accept() here would be uninterruptible.
      // poll() rather than select(): an fd >= FD_SETSIZE (1024) would make
      // FD_SET write past the end of fd_set, and a long-running engine can
      // hold more than 1024 descriptors by the time the console starts.
      pollfd waits[2];
      waits[0].fd = impl_->listen_sock;
      waits[0].events = POLLIN;
      waits[0].revents = 0;
      waits[1].fd = impl_->wake_read;
      waits[1].events = POLLIN;
      waits[1].revents = 0;
      const int ready = poll(waits, 2, -1);
      if (ready < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (waits[1].revents != 0) break;  // stop() asked us to end
      if ((waits[0].revents & POLLIN) == 0) continue;
#endif
      SocketHandle client = accept(impl_->listen_sock, nullptr, nullptr);
      if (client == kInvalidSocket) {
#ifndef _WIN32
        // A peer that vanished between poll() and accept(), a signal, or a
        // momentary fd shortage must not kill the console for the rest of the
        // process; only a genuinely broken listener ends the loop.
        if (errno == EINTR || errno == ECONNABORTED || errno == EAGAIN ||
            errno == EWOULDBLOCK || errno == EMFILE || errno == ENFILE) {
          continue;
        }
#endif
        break;
      }

      set_socket_timeouts(client, kSocketTimeoutMs);
      std::string line;
      char buf[256];
      // SO_RCVTIMEO bounds ONE recv, not the whole read. A client that sends a
      // byte just inside each timeout would keep this loop alive forever and
      // wedge stop(), so the whole request gets a deadline and the stop flag is
      // honoured between reads.
      const auto read_deadline =
          std::chrono::steady_clock::now() + std::chrono::milliseconds(kSocketTimeoutMs);
      while (!impl_->stop_requested.load()) {
        if (std::chrono::steady_clock::now() >= read_deadline) {
          line.clear();  // incomplete request: answer nothing, drop the client
          break;
        }
#ifdef _WIN32
        const int n = recv(client, buf, sizeof(buf), 0);
#else
        const ssize_t n = recv(client, buf, sizeof(buf), 0);
#endif
        if (n <= 0) break;
        line.append(buf, static_cast<std::size_t>(n));
        if (line.find('\n') != std::string::npos) break;
        if (line.size() > kMaxRequestBytes) {  // no unbounded growth from a peer
          line.clear();
          break;
        }
      }
      if (impl_->stop_requested.load()) {
        close_socket(client);
        break;
      }

      // Execute on the owner thread: this thread only queues the line and
      // waits, so command handlers never run while the engine is mid-frame.
      CommandResult res{false, "empty command"};
      if (!line.empty()) {
        std::future<CommandResult> pending = console_.enqueue(line);
        if (pending.wait_for(std::chrono::milliseconds(kPumpWaitMs)) ==
            std::future_status::ready) {
          res = pending.get();
        } else {
          res = {false, "console not pumped (call Console::pump() each frame)"};
        }
      }
      std::string reply = (res.ok ? "OK " : "ERR ") + res.output + "\n";
      send(client, reply.data(), static_cast<int>(reply.size()), 0);
      close_socket(client);
    }
  });
  } catch (...) {
    running_ = false;
    port_ = 0;
    close_socket(impl_->listen_sock);
    impl_->listen_sock = kInvalidSocket;
#ifndef _WIN32
    if (impl_->wake_write >= 0) close(impl_->wake_write);
    if (impl_->wake_read >= 0) close(impl_->wake_read);
    impl_->wake_write = -1;
    impl_->wake_read = -1;
#endif
    return false;
  }
  return true;
}

void LocalConsoleServer::stop() {
  if (!impl_ || !running_) return;
  impl_->stop_requested = true;
#ifndef _WIN32
  // Wake the accept thread first: on POSIX, closing the listener underneath it
  // would leave it blocked and the join() below would never return.
  if (impl_->wake_write >= 0) {
    const char byte = 1;
    ssize_t written = 0;
    do {
      written = write(impl_->wake_write, &byte, 1);
    } while (written < 0 && errno == EINTR);
  }
  if (impl_->thread.joinable()) impl_->thread.join();
  close_socket(impl_->listen_sock);
  impl_->listen_sock = kInvalidSocket;
  if (impl_->wake_write >= 0) close(impl_->wake_write);
  if (impl_->wake_read >= 0) close(impl_->wake_read);
  impl_->wake_write = -1;
  impl_->wake_read = -1;
#else
  close_socket(impl_->listen_sock);
  impl_->listen_sock = kInvalidSocket;
  if (impl_->thread.joinable()) impl_->thread.join();
#endif
  running_ = false;
  port_ = 0;
}

CommandResult LocalConsoleServer::send_command(std::uint16_t port,
                                               std::string_view line) {
  ensure_wsa();
  SocketHandle s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == kInvalidSocket) return {false, "socket failed"};

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

  // A listener that accepted but never replies (or a console nobody pumps)
  // must fail this call instead of blocking the caller forever.
  set_socket_timeouts(s, kSocketTimeoutMs);

  if (connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
    close_socket(s);
    return {false, "connect failed"};
  }

  std::string payload(line);
  if (payload.empty() || payload.back() != '\n') payload.push_back('\n');
  send(s, payload.data(), static_cast<int>(payload.size()), 0);

  std::string reply;
  char buf[256];
  for (;;) {
#ifdef _WIN32
    const int n = recv(s, buf, sizeof(buf), 0);
#else
    const ssize_t n = recv(s, buf, sizeof(buf), 0);
#endif
    if (n <= 0) break;
    reply.append(buf, static_cast<std::size_t>(n));
    if (reply.find('\n') != std::string::npos) break;
  }
  close_socket(s);

  while (!reply.empty() && (reply.back() == '\n' || reply.back() == '\r')) {
    reply.pop_back();
  }
  if (reply.starts_with("OK ")) {
    return {true, reply.substr(3)};
  }
  if (reply.starts_with("ERR ")) {
    return {false, reply.substr(4)};
  }
  return {false, reply};
}

}  // namespace poko::foundation
