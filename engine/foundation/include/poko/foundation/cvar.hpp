#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace poko::foundation {

// ENG-35: Typed CVars and console command system (spec 21 "Console and CVars").
//
// Threading contract: every method except enqueue()/pump()/pending_count()
// must be called from one owner thread (the thread that runs the game loop).
// Commands arriving from another thread - the loopback console server's accept
// thread above all - go through enqueue() and are executed by pump() on the
// owner thread, so command handlers never touch engine state off-thread.
enum class CVarFlag : std::uint8_t {
  none = 0,
  archive = 1u << 0,
  read_only = 1u << 1,
  cheat = 1u << 2,
  replicated = 1u << 3,
};

[[nodiscard]] constexpr CVarFlag operator|(CVarFlag a, CVarFlag b) noexcept {
  return static_cast<CVarFlag>(static_cast<std::uint8_t>(a) |
                               static_cast<std::uint8_t>(b));
}

[[nodiscard]] constexpr bool has_flag(CVarFlag mask, CVarFlag bit) noexcept {
  return (static_cast<std::uint8_t>(mask) & static_cast<std::uint8_t>(bit)) != 0;
}

using CVarValue = std::variant<bool, std::int64_t, double, std::string>;

struct CVarChangeRecord {
  std::string name;
  std::string old_value;
  std::string new_value;
};

struct CommandResult {
  bool ok = true;
  std::string output;
};

using CommandHandler =
    std::function<CommandResult(const std::vector<std::string_view>& args)>;

class Console {
 public:
  explicit Console(bool shipping_mode = false);

  // Registers a typed CVar; returns false on duplicate or empty name.
  bool register_cvar(std::string name,
                     CVarValue initial,
                     CVarFlag flags = CVarFlag::none,
                     std::string description = "");

  // Registers a named console command; returns false on duplicate or empty name.
  bool register_command(std::string name,
                        CommandHandler handler,
                        std::string description = "");

  // Sets a CVar from a string representation, logging old -> new value.
  [[nodiscard]] CommandResult set_cvar_string(std::string_view name,
                                              std::string_view value_text);

  // Returns the current value of a CVar, or nullopt if unknown.
  [[nodiscard]] std::optional<CVarValue> get_cvar(std::string_view name) const;

  // Formats a CVar's current value as a string, or nullopt if unknown.
  [[nodiscard]] std::optional<std::string> format_cvar(
      std::string_view name) const;

  // Executes one console command line (e.g. "set foo 42", "get foo", "cmd a b").
  [[nodiscard]] CommandResult execute(std::string_view line);

  // Thread-safe. Queues `line` for execution on the owner thread and returns
  // the future that receives the result once pump() runs it.
  [[nodiscard]] std::future<CommandResult> enqueue(std::string line);

  // Executes every queued line on the calling (owner) thread. Returns how many
  // lines ran. Call once per frame; a no-op when nothing is queued.
  std::size_t pump();

  // Number of lines waiting for pump().
  [[nodiscard]] std::size_t pending_count() const;

  // Returns sorted matching CVar and command names starting with `prefix`.
  [[nodiscard]] std::vector<std::string> autocomplete(
      std::string_view prefix) const;

  // Returns the recorded history of CVar changes (old -> new).
  [[nodiscard]] const std::vector<CVarChangeRecord>& change_log() const noexcept {
    return change_log_;
  }

 private:
  struct CVarEntry {
    std::string name;
    CVarValue value;
    CVarFlag flags = CVarFlag::none;
    std::string description;
  };

  struct CommandEntry {
    std::string name;
    CommandHandler handler;
    std::string description;
  };

  struct PendingCommand {
    std::string line;
    std::promise<CommandResult> done;
  };

  bool shipping_mode_ = false;
  std::vector<CVarEntry> cvars_;
  std::vector<CommandEntry> commands_;
  std::vector<CVarChangeRecord> change_log_;
  mutable std::mutex queue_mutex_;
  std::vector<PendingCommand> queue_;
};

// Local loopback TCP console server (127.0.0.1) for automated test control.
class LocalConsoleServer {
 public:
  explicit LocalConsoleServer(Console& console);
  ~LocalConsoleServer();

  LocalConsoleServer(const LocalConsoleServer&) = delete;
  LocalConsoleServer& operator=(const LocalConsoleServer&) = delete;

  // Binds 127.0.0.1 on `port` (0 = ephemeral) and begins accepting commands.
  [[nodiscard]] bool start(std::uint16_t port = 0);

  // Stops the listener thread and closes the socket.
  void stop();

  [[nodiscard]] std::uint16_t port() const noexcept { return port_; }
  [[nodiscard]] bool running() const noexcept { return running_; }

  // Sends one command line to 127.0.0.1:`port` and returns the response line.
  [[nodiscard]] static CommandResult send_command(std::uint16_t port,
                                                  std::string_view line);

 private:
  struct Impl;
  Console& console_;
  Impl* impl_ = nullptr;
  std::uint16_t port_ = 0;
  bool running_ = false;
};

}  // namespace poko::foundation
