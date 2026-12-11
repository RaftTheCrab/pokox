#ifndef POKO_HOST_RULE_RUNNER_HPP
#define POKO_HOST_RULE_RUNNER_HPP

#include "poko/mute/declaration.hpp"
#include "poko/mute/emit.hpp"
#include "poko/mute/lower.hpp"
#include "poko/mute/register_vm.hpp"
#include "poko/mute/stdlib_world.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace poko::host {

// F-06: Server-side Mute rule compiler and per-tick runner.
// Compiles a Mute module once and executes `fn tick(n: i32) -> i32` against
// a session's `WorldHostContext`, flushing deferred transforms each tick.
class HostRuleRunner {
 public:
  static constexpr std::size_t kCallArgBase = 224;
  static constexpr std::size_t kTickBudget = 100'000;

  [[nodiscard]] bool load(std::string_view rule_source) {
    ready_ = false;
    error_.clear();
    emitted_ = {};
    capabilities_.clear();
    entry_ = 0;

    const mute::DeclarationResult parsed = mute::parse_declarations(rule_source);
    const auto* ast = std::get_if<mute::DeclarationAst>(&parsed);
    if (!ast) {
      error_ = "rule parse failed";
      return false;
    }
    const mute::LowerModuleResult lowered = mute::lower_module(*ast);
    if (!lowered.ok()) {
      error_ = "rule lower failed";
      return false;
    }

    bool found_tick = false;
    for (std::size_t i = 0; i < lowered.module.functions.size(); ++i) {
      if (lowered.module.functions[i].name == "tick") {
        entry_ = static_cast<std::uint32_t>(i);
        found_tick = true;
        break;
      }
    }
    if (!found_tick) {
      error_ = "rule missing fn tick(n: i32) -> i32";
      return false;
    }

    emitted_ = mute::emit_bytecode(lowered.module);
    if (!emitted_.ok()) {
      error_ = "rule emit failed";
      return false;
    }

    capabilities_.assign(emitted_.functions.size(), 0x3FFu);
    ready_ = true;
    return true;
  }

  [[nodiscard]] bool is_ready() const noexcept { return ready_; }
  [[nodiscard]] const std::string& error() const noexcept { return error_; }

  // Runs `tick(tick_index)` against `world` and flushes deferred writes.
  // Returns the integer point delta from the rule, or 0 on trap (recording error).
  [[nodiscard]] std::int32_t step(mute::WorldHostContext& world,
                                  std::int32_t tick_index,
                                  std::string* out_error = nullptr) const {
    if (!ready_) return 0;

    mute::HostcallTable table;
    for (const mute::HostcallDef& def : mute::world_hostcall_defs(world)) {
      if (table.add(def) != mute::HostcallTable::AddError::ok) {
        if (out_error) *out_error = "world hostcall registration failed";
        return 0;
      }
    }

    mute::VmModule module{emitted_.functions, capabilities_};
    mute::VmEnvironment env;
    env.hostcalls = &table;
    env.capabilities =
        mute::capability_replicate | mute::capability_spawn | mute::capability_ui;

    std::array<std::int32_t, 256> regs{};
    regs[kCallArgBase] = tick_index;
    const mute::VmResult res =
        mute::run_register_module(module, entry_, regs, kTickBudget, &env);
    if (const auto* err = std::get_if<mute::VmError>(&res)) {
      if (out_error) *out_error = "mute vm trap code " + std::to_string(static_cast<int>(err->code));
      return 0;
    }
    (void)mute::world_flush(world);
    const auto* points = std::get_if<std::int32_t>(&res);
    return points ? *points : 0;
  }

 private:
  mute::EmitResult emitted_{};
  std::vector<std::uint32_t> capabilities_;
  std::uint32_t entry_ = 0;
  std::string error_;
  bool ready_ = false;
};

}  // namespace poko::host

#endif
