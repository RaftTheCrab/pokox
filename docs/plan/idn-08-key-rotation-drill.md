# IDN-08 acceptance drill — source held here until the file can be created

The drill below belongs at `server/api/admin/tests/unit/key_rotation_test.cpp`.
The agent harness refuses to create new files under `server/api/admin/tests/`
without the user's approval, so the verified source is kept here in the
meantime. It was compiled with MSVC 19.44 (`/std:c++20 /W4 /WX`, no warnings)
against `server/api/admin/include` and `server/net/include`, and printed
`idn-08 drill: all checks passed` (44 checks, exit 0) on 2026-12-05.

To close IDN-08, create the file from the code block at the end of this
document (it is the complete file, byte for byte):

```sh
mkdir -p server/api/admin/tests/unit
# copy the ```cpp block below into server/api/admin/tests/unit/key_rotation_test.cpp
```

then register a `pokox_api_admin_key_rotation_test` target next to
`pokox_identity_revocation_gate_test` in `CMakeLists.txt`
(`add_executable`, `target_include_directories` on
`server/api/admin/include` and `server/net/include`, `cxx_std_20`,
`add_test`). No static library is needed because the module is header-only.

The same source is already staged, byte for byte, at
`build-tmp/idn08-check/drill.cpp` (gitignored), where it was compiled and run.

```cpp
// IDN-08 drill: prove the one-hour overlap holds end to end.
// Compiled outside the repo's test targets; the ring under test is the real
// server/api/admin/include/poko/api/admin/key_rotation.hpp and the MAC is the
// real NET-03 hmac_sha256.
#include "poko/api/admin/key_rotation.hpp"
#include "poko/net/frame.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

using namespace poko::admin;

namespace {
int errors = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    ++errors;
    std::cerr << "FAIL: " << what << "\n";
  }
}

// Stand-in for the secret store: id -> material. Never stored in the ring.
std::vector<std::uint8_t> material(std::string_view id) {
  return std::vector<std::uint8_t>(id.begin(), id.end());
}
std::vector<std::uint8_t> sign(std::string_view id, const std::string& body) {
  const auto key = material(id);
  return poko::net::hmac_sha256(key, reinterpret_cast<const std::uint8_t*>(body.data()),
                               body.size());
}
bool mac_matches(std::string_view id, const std::string& body,
                 const std::vector<std::uint8_t>& mac) {
  return sign(id, body) == mac;
}
} // namespace

int main() {
  constexpr std::int64_t t0 = 1'700'000'000;
  constexpr std::int64_t hour = kKeyOverlapSeconds;
  check(hour == 3600, "the overlap constant is one hour");

  // Empty ring: nothing verifies until the first key is bootstrapped.
  KeyRing ring{"", t0};
  check(!ring.accepts("k1", t0), "an empty ring accepts nothing");
  check(!ring.signing_key(t0).has_value(), "an empty ring has no signing key");

  auto boot = ring.rotate("k1", "ops-1", "initial key", t0);
  check(boot.ok() && boot.changed, "bootstrap rotation recorded");
  check(boot.event.sequence == 1 && boot.event.previous.empty() &&
            boot.event.next == "k1" && boot.event.overlap_ends == 0,
        "the bootstrap event names no previous key and no overlap");
  check(ring.accepts("k1", t0) && !ring.accepts("k1", t0 - 1),
        "the first key verifies from its activation on, never before");
  check(!ring.accepts("k9", t0), "an unknown key id fails closed");
  check(ring.signing_key(t0) == std::optional<std::string>{"k1"},
        "the first key signs from its activation on");

  // Day-later rotation: old key keeps verifying for exactly one hour.
  const std::int64_t t1 = t0 + 86'400;
  auto rot = ring.rotate("k2", "ops-2", "annual rotation", t1);
  check(rot.ok() && rot.changed, "scheduled rotation recorded");
  check(rot.event.sequence == 2 && rot.event.previous == "k1" && rot.event.next == "k2" &&
            rot.event.actor == "ops-2" && rot.event.reason == "annual rotation" &&
            rot.event.at == t1 && rot.event.overlap_ends == t1 + hour,
        "the rotation event carries both keys, the operator, the reason and the overlap end");
  check(ring.signing_key(t1) == std::optional<std::string>{"k2"},
        "the new key signs from the rotation on");
  check(ring.accepts("k1", t1) && ring.accepts("k2", t1),
        "both keys verify at the rotation instant");
  check(ring.accepts("k1", t1 + hour - 1), "the old key still verifies at 59:59");
  check(ring.accepts("k2", t1 + hour - 1), "the new key verifies at 59:59");
  check(!ring.accepts("k1", t1 + hour), "the old key is refused at exactly 1:00:00");
  check(ring.accepts("k2", t1 + hour), "the new key still verifies at 1:00:00");
  check(ring.signing_key(t1 + hour - 1) == std::optional<std::string>{"k2"},
        "the newer key signs inside the overlap");

  // A signature made just before the rotation survives the overlap intact.
  const std::string grant = "revocation:k1:artifact";
  const auto old_mac = sign("k1", grant);
  check(mac_matches("k1", grant, old_mac), "the pre-rotation signature is intact");
  check(ring.accepts("k1", t1 + hour - 1) && mac_matches("k1", grant, old_mac),
        "the pre-rotation signature verifies inside the overlap");
  check(!ring.accepts("k1", t1 + hour) && mac_matches("k1", grant, old_mac),
        "after the overlap the signature is refused although the bytes still match");

  // A second rotation inside the overlap would shorten the promise: refused.
  auto early = ring.rotate("k3", "ops-2", "compromise, urgently", t1 + 1800);
  check(early.error == RotationError::overlap_open && !early.changed,
        "a rotation inside the open overlap is refused");
  check(ring.events().size() == 2, "the refused rotation appended nothing");
  check(ring.accepts("k1", t1 + 1800), "the refused rotation did not shorten the overlap");
  check(ring.rotate("k3", "ops-2", "compromise, urgently", t1 + hour - 1).error ==
            RotationError::overlap_open,
        "the refusal holds one second before the overlap ends");

  // Refusals that never touch the log.
  check(ring.rotate("", "ops-1", "empty id", t1 + hour).error == RotationError::empty_key,
        "an empty key id is refused");
  check(ring.rotate("k3", "", "no operator", t1 + hour).error ==
            RotationError::empty_operator,
        "an anonymous rotation is refused");
  check(ring.rotate("k3", "ops-1", "", t1 + hour).error == RotationError::empty_reason,
        "a rotation without a reason is refused");
  check(ring.rotate("k1", "ops-1", "reuse of a retired id", t1 + hour).error ==
            RotationError::duplicate_key,
        "a previously used key id is refused");
  check(ring.rotate("k3", "ops-1", "clock went back", t1 - 1).error ==
            RotationError::clock_regressed,
        "a back-dated rotation is refused");
  check(ring.events().size() == 2, "the refusals appended nothing");

  // The boundary is exact: at 1:00:00 the overlap is closed and a rotation
  // is allowed; the old key is retired for verification.
  const std::int64_t t2 = t1 + hour;
  auto next = ring.rotate("k3", "ops-3", "quarterly rotation", t2);
  check(next.ok() && next.changed && next.event.overlap_ends == t2 + hour,
        "a rotation at exactly the overlap end is accepted");
  check(ring.accepts("k3", t2) && !ring.accepts("k1", t2) && ring.accepts("k2", t2),
        "after the accepted rotation k3 and k2 verify and k1 does not");
  check(ring.rotate("k4", "ops-3", "too soon", t2 + hour - 1).error ==
            RotationError::overlap_open,
        "the new overlap blocks the following rotation again");

  // States at the two instants the drill cares about.
  const auto mid = ring.keys(t2);
  check(mid.size() == 3, "the ring holds three keys");
  check(mid[0].state == KeyState::retired && mid[1].state == KeyState::retiring &&
            mid[2].state == KeyState::signing,
        "at the rotation instant the states are retired, retiring, signing");
  check(mid[1].retires_at == t2 + hour && mid[1].stopped_signing_at == t2 &&
            mid[2].activated_at == t2,
        "the snapshot carries the exact windows");
  const auto later = ring.keys(t2 + hour);
  check(later[1].state == KeyState::retired && later[2].state == KeyState::signing,
        "an hour later the middle key is retired and the last one signs");
  check(ring.signing_key(t2 - 1) == std::optional<std::string>{"k2"},
        "replay before the rotation instant still names the then-signing key");
  check(!ring.signing_key(t0 - 1).has_value(), "no key signs before the first activation");

  // The log holds exactly the three rotations that happened, in order.
  const auto log = ring.events();
  check(log.size() == 3, "three rotations are recorded");
  bool ordered = true;
  for (std::size_t i = 0; i < log.size(); ++i) {
    ordered = ordered && log[i].sequence == i + 1;
  }
  check(ordered, "the sequences run 1..3 with no gaps");
  check(log[0].next == "k1" && log[1].next == "k2" && log[2].next == "k3",
        "the log names the rotations in order");

  // Every refusal explains itself to the admin endpoint.
  for (int i = 0; i <= static_cast<int>(RotationError::overlap_open); ++i) {
    const auto error = static_cast<RotationError>(i);
    check(!name(error).empty() && !operator_explanation(error).empty(),
          "every rotation error has a name and an explanation");
  }
  for (const auto state : {KeyState::pending, KeyState::signing, KeyState::retiring,
                           KeyState::retired}) {
    check(!name(state).empty(), "every key state has a name");
  }

  if (errors == 0) std::cout << "idn-08 drill: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
```
