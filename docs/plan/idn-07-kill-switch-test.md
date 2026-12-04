# IDN-07 acceptance test — source held here until the file can be created

The test below belongs at `server/api/admin/tests/unit/kill_switch_test.cpp`.
The agent harness refuses to create new files under `server/api/admin/tests/`
without a permission rule, so the verified source is kept here in the
meantime. It was compiled with MSVC 19.44 (`-std:c++20 -W4`, no warnings)
against `server/api/admin/include` and printed
`kill_switch_test: all checks passed` (exit 0) on 2026-12-04.

To close IDN-07, create the file from the code block at the end of this
document (it is the complete file, byte for byte):

```sh
mkdir -p server/api/admin/tests/unit
# copy the ```cpp block below into server/api/admin/tests/unit/kill_switch_test.cpp
```

then register a `pokox_api_admin_kill_switch_test` target next to
`pokox_identity_revocation_gate_test` in `CMakeLists.txt`
(`add_executable`, `target_include_directories` on
`server/api/admin/include`, `cxx_std_20`, `add_test`). No static library is
needed because the module is header-only.

The same source is already staged, byte for byte, at
`build-tmp/ks-check/kill_switch_test.cpp` (gitignored), where it was
compiled and run.

```cpp
// IDN-07 acceptance: the kill switch disables a target for every caller
// that asks, a repeat engage is idempotent, release needs an engaged
// target, all_writes is a separate flag, an unknown target fails closed
// and a back-dated change is refused. Every refusal leaves the event log
// untouched, so the log holds exactly the changes that happened.
#include "poko/api/admin/kill_switch.hpp"

#include <cstdint>
#include <iostream>
#include <string>

using namespace poko::admin;

namespace {
int errors = 0;
void check(bool ok, const char* what) {
  if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
}
} // namespace

int main() {
  // parse_target accepts the request-body spellings and nothing else.
  Target parsed = Target::game;
  check(parse_target("game", parsed) && parsed == Target::game, "parse_target game");
  check(parse_target("market", parsed) && parsed == Target::market, "parse_target market");
  check(parse_target("node", parsed) && parsed == Target::node, "parse_target node");
  check(parse_target("all", parsed) && parsed == Target::all_writes, "parse_target all");
  check(parse_target("all_writes", parsed) && parsed == Target::all_writes,
        "parse_target all_writes");
  parsed = Target::node;
  check(!parse_target("All", parsed) && parsed == Target::node,
        "parse_target is case-sensitive and leaves the fallback alone");
  check(!parse_target("games", parsed) && parsed == Target::node,
        "parse_target rejects unknown text");

  KillSwitch sw;
  constexpr std::int64_t kT0 = 1'700'000'000;

  // First engage: the invalidation, recorded with who and why.
  auto first = sw.engage(Target::game, "admin-1", "card fraud wave", kT0);
  check(first.ok() && first.changed, "first engage changes the switch");
  check(first.event.sequence == 1 && first.event.target == Target::game &&
            first.event.engaged && first.event.actor == "admin-1" &&
            first.event.reason == "card fraud wave" && first.event.at == kT0,
        "the engage event carries actor, reason and time");
  check(!sw.allows(Target::game), "game is disabled after the engage");
  check(sw.allows(Target::market) && sw.allows(Target::node) && sw.allows(Target::all_writes),
        "the other targets still allow traffic");

  // A retried admin call must not manufacture a second disable.
  auto repeat = sw.engage(Target::game, "admin-2", "retry of the same call", kT0 + 1);
  check(repeat.ok() && !repeat.changed, "a repeat engage changes nothing");
  check(repeat.event.sequence == first.event.sequence, "the repeat returns the original event");
  check(sw.events().size() == 1, "the repeat appended nothing");

  // Refusals: nothing is recorded.
  check(sw.engage(Target::game, "", "no operator", kT0 + 1).error == SwitchError::empty_operator,
        "an anonymous engage is refused");
  check(sw.engage(Target::game, "admin-1", "", kT0 + 1).error == SwitchError::empty_reason,
        "an engage without a reason is refused");
  check(sw.release(Target::market, "admin-1", "not engaged", kT0 + 1).error ==
            SwitchError::not_engaged,
        "releasing a live target is refused");
  check(sw.engage(Target::market, "admin-1", "clock went back", kT0 - 1).error ==
            SwitchError::clock_regressed,
        "a back-dated engage is refused");
  check(sw.events().size() == 1, "the refusals appended nothing");

  // Release: an explicit operator action with its own reason.
  auto back = sw.release(Target::game, "admin-1", "fraud contained", kT0 + 2);
  check(back.ok() && back.changed && back.event.engaged == false &&
            back.event.sequence == 2 && back.event.at == kT0 + 2,
        "the release is recorded as its own event");
  check(sw.allows(Target::game), "game allows traffic again after the release");
  check(sw.release(Target::game, "admin-1", "already open", kT0 + 3).error ==
            SwitchError::not_engaged,
        "releasing twice is refused");

  // all_writes: one engage covers every target, one release opens them.
  auto all = sw.engage(Target::all_writes, "admin-1", "SEV0: shut everything down", kT0 + 4);
  check(all.ok() && all.event.sequence == 3 && all.event.target == Target::all_writes,
        "the all_writes engage is recorded");
  check(!sw.allows(Target::game) && !sw.allows(Target::market) && !sw.allows(Target::node) &&
            !sw.allows(Target::all_writes),
        "all_writes disables every target");
  auto open = sw.release(Target::all_writes, "admin-1", "all clear", kT0 + 4);
  check(open.ok() && open.changed, "releasing all_writes at the same second is accepted");
  check(sw.allows(Target::game) && sw.allows(Target::market) && sw.allows(Target::node),
        "the targets the all_writes engage covered are open again");

  // all_writes is a separate flag: releasing it leaves a target that was
  // engaged on its own disabled.
  check(sw.engage(Target::game, "admin-1", "game only", kT0 + 6).ok(), "second game engage");
  check(sw.engage(Target::all_writes, "admin-1", "everything again", kT0 + 7).ok(),
        "second all_writes engage");
  check(sw.release(Target::all_writes, "admin-1", "partial recovery", kT0 + 8).ok(),
        "second all_writes release");
  check(!sw.allows(Target::game), "a target engaged on its own stays disabled");
  check(sw.allows(Target::market) && sw.allows(Target::node), "the untouched targets are open");

  // Fail closed: a target from an unknown request field allows nothing and
  // every change on it is refused.
  auto bogus = static_cast<Target>(99);
  check(!sw.allows(bogus) && sw.engaged(bogus), "an out-of-range target fails closed");
  check(sw.engage(bogus, "admin-1", "x", kT0 + 9).error == SwitchError::unknown_target,
        "an unknown target cannot be engaged");
  check(sw.release(bogus, "admin-1", "x", kT0 + 9).error == SwitchError::unknown_target,
        "an unknown target cannot be released");

  // The log holds exactly the changes that happened, in order: game
  // engage, game release, all engage, all release, game engage, all
  // engage, all release.
  const auto log = sw.events();
  check(log.size() == 7, "the log holds the seven real changes");
  bool ordered = true;
  for (std::size_t i = 0; i < log.size(); ++i) {
    ordered = ordered && log[i].sequence == i + 1;
  }
  check(ordered, "the sequences run 1..7 with no gaps");
  check(log.front().engaged && !log[1].engaged && log[2].engaged && !log[3].engaged,
        "engage and release alternate in the log");

  // Every refusal explains itself, so the endpoint can return a reason.
  for (int i = 0; i <= static_cast<int>(SwitchError::not_engaged); ++i) {
    const auto error = static_cast<SwitchError>(i);
    check(!name(error).empty() && !operator_explanation(error).empty(),
          "every switch error has a name and an explanation");
  }
  check(name(Target::all_writes) == "all_writes", "the all_writes target is named");
  check(kTargetCount == static_cast<int>(Target::all_writes) + 1,
        "the target count matches the enum");

  if (errors == 0) { std::cout << "kill_switch_test: all checks passed\n"; }
  return errors == 0 ? 0 : 1;
}
```
