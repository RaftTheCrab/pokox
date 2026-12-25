#include "poko/foundation/cvar.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

namespace {

using poko::foundation::CommandResult;
using poko::foundation::Console;
using poko::foundation::CVarFlag;
using poko::foundation::LocalConsoleServer;

void test_cvars_flags_and_change_log() {
  Console con(false);
  assert(con.register_cvar("r_fov", std::int64_t{90}, CVarFlag::archive));
  assert(con.register_cvar("g_tick_hz", std::int64_t{20}, CVarFlag::read_only));
  assert(con.register_cvar("sv_god", false, CVarFlag::cheat));
  assert(con.register_cvar("sv_gravity", 9.81, CVarFlag::replicated));
  assert(con.register_cvar("cl_name", std::string("Player"), CVarFlag::archive));
  assert(!con.register_cvar("r_fov", std::int64_t{60}));

  assert(con.execute("get r_fov").output == "90");
  const CommandResult r1 = con.execute("set r_fov 105");
  assert(r1.ok && r1.output == "105");
  assert(con.change_log().size() == 1);
  assert(con.change_log()[0].name == "r_fov");
  assert(con.change_log()[0].old_value == "90");
  assert(con.change_log()[0].new_value == "105");

  // ReadOnly cannot change.
  const CommandResult ro = con.execute("set g_tick_hz 60");
  assert(!ro.ok);
  assert(con.format_cvar("g_tick_hz") == "20");

  // Type validation.
  assert(!con.execute("set r_fov not_an_int").ok);
  assert(con.execute("set sv_god true").ok);

  // Shipping mode disables Cheat CVars.
  Console ship(true);
  assert(ship.register_cvar("sv_god", false, CVarFlag::cheat));
  assert(!ship.execute("set sv_god true").ok);
  assert(ship.format_cvar("sv_god") == "false");
}

void test_commands_and_autocomplete() {
  Console con(false);
  assert(con.register_cvar("r_fov", std::int64_t{90}));
  assert(con.register_cvar("r_vsync", true));
  assert(con.register_command(
      "r_ping",
      [](const std::vector<std::string_view>& args) -> CommandResult {
        if (args.empty()) return {true, "pong"};
        return {true, std::string("pong:") + std::string(args[0])};
      }));

  const auto ac = con.autocomplete("r_");
  assert(ac.size() == 3);
  assert(ac[0] == "r_fov");
  assert(ac[1] == "r_ping");
  assert(ac[2] == "r_vsync");

  assert(con.execute("r_ping").output == "pong");
  assert(con.execute("r_ping 42").output == "pong:42");
}

void test_deferred_commands_run_only_on_pump() {
  Console con(false);
  assert(con.register_cvar("r_fov", std::int64_t{90}, CVarFlag::archive));

  std::future<CommandResult> pending = con.enqueue("set r_fov 111");
  assert(con.pending_count() == 1);
  assert(std::get<std::int64_t>(*con.get_cvar("r_fov")) == 90);  // not yet

  assert(con.pump() == 1);
  assert(con.pending_count() == 0);
  assert(pending.get().ok);
  assert(std::get<std::int64_t>(*con.get_cvar("r_fov")) == 111);
  assert(con.pump() == 0);  // empty queue is a no-op
}

void test_local_socket_drives_commands() {
  Console con(false);
  assert(con.register_cvar("r_fov", std::int64_t{90}, CVarFlag::archive));
  assert(con.register_command(
      "echo",
      [](const std::vector<std::string_view>& args) -> CommandResult {
        return {true, args.empty() ? "" : std::string(args[0])};
      }));

  LocalConsoleServer server(con);
  assert(server.start(0));
  assert(server.running());
  assert(server.port() != 0);

  // The server queues lines and waits; the owner thread must pump, exactly as
  // the frame loop will.
  std::atomic<bool> pumping{true};
  std::thread pump_thread([&con, &pumping] {
    while (pumping.load()) {
      con.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const CommandResult r1 =
      LocalConsoleServer::send_command(server.port(), "set r_fov 110");
  assert(r1.ok && r1.output == "110");

  const CommandResult r2 =
      LocalConsoleServer::send_command(server.port(), "get r_fov");
  assert(r2.ok && r2.output == "110");

  const CommandResult r3 =
      LocalConsoleServer::send_command(server.port(), "echo \"hello socket\"");
  assert(r3.ok && r3.output == "hello socket");

  const CommandResult r4 =
      LocalConsoleServer::send_command(server.port(), "unknown_cmd");
  assert(!r4.ok);

  pumping.store(false);
  pump_thread.join();
  server.stop();
  assert(!server.running());
}

}  // namespace

int main() {
  test_cvars_flags_and_change_log();
  test_commands_and_autocomplete();
  test_deferred_commands_run_only_on_pump();
  test_local_socket_drives_commands();
  std::cout << "cvar_test: all checks passed\n";
  return 0;
}
