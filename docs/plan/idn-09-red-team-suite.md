# IDN-09 red-team suite — source held here until the file can be created

The 20-pattern suite below belongs at `server/tests/security/red_team_suite.cpp`
(the path `docs/structure.md` plans for the server security tests). The agent
harness refuses to create new test files without the user's approval, so the
verified source is kept here in the meantime. It was compiled with MSVC 19.44
(`/std:c++20 /W4`) against `server/net/include` and
`server/api/admin/include`, and printed
`red-team suite: 20/20 patterns blocked the attack` (exit 0) on 2026-12-05.
The only compiler warnings are pre-existing C4189 warnings from
`poko/net/crypto_aead.hpp` at `/W4` (not from the suite).

To close IDN-09:

1. Create the file from the code block at the end of this document (it is the
   complete file, byte for byte):

   ```sh
   mkdir -p server/tests/security
   # copy the ```cpp block below into server/tests/security/red_team_suite.cpp
   ```

2. Register it next to the other server tests in the root `CMakeLists.txt`:

   ```cmake
   add_executable(pokox_red_team_suite
     server/tests/security/red_team_suite.cpp)
   target_include_directories(pokox_red_team_suite PRIVATE
     server/net/include
     server/api/admin/include)
   target_compile_features(pokox_red_team_suite PRIVATE cxx_std_20)
   add_test(NAME pokox_red_team_suite COMMAND pokox_red_team_suite)
   ```

3. CI needs no workflow change: `.github/workflows/ci.yml` runs
   `ctest ... --no-tests=error` in all three build legs, so the suite runs on
   every push and pull request ("20-pattern red-team suite every release" from
   spec 17 operations).

The same source is already staged, byte for byte, at
`build-tmp/idn09-check/suite.cpp` (gitignored), where it was compiled and run.

```cpp
// IDN-09: the 20-pattern red-team suite (spec 17 operations: "20-pattern
// red-team suite every release"). Each pattern is one attack on a landed
// security path and passes only when the attack is blocked: the datagram
// plane (NET-03 HMAC framing), the game-plane AEAD (NET-09), the SEV0 kill
// switch (IDN-07) and the one-hour key rotation (IDN-08). A failed pattern
// names the attack that got through; CI runs this executable through ctest
// on every push, so a regression that reopens any pattern fails the build.
#include "poko/api/admin/key_rotation.hpp"
#include "poko/api/admin/kill_switch.hpp"
#include "poko/net/crypto_aead.hpp"
#include "poko/net/frame.hpp"

#include <cstdint>
#include <deque>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace poko;

struct Pattern {
  const char* name;
  bool (*run)();
};

const std::vector<std::uint8_t> kSessionKey{1, 2, 3, 4};
const std::vector<std::uint8_t> kOtherKey{9, 9, 9};
const std::vector<std::uint8_t> kPayload{'h', 'e', 'l', 'l', 'o'};

net::FrameHeader header_with_seq(std::uint32_t seq) {
  net::FrameHeader header;
  header.session_id = 7;
  header.seq = seq;
  return header;
}

// A datagram whose body is re-MACed after the edit, so the parse reaches the
// structural check the pattern targets instead of failing at the HMAC.
std::vector<std::uint8_t> remac(const std::vector<std::uint8_t>& body) {
  auto out = body;
  const auto mac = net::hmac_sha256(kSessionKey, body.data(), body.size());
  out.insert(out.end(), mac.begin(), mac.begin() + net::kHmacBytes);
  return out;
}

std::vector<std::uint8_t> frame_body(const net::FrameHeader& header,
                                     const std::vector<std::uint8_t>& payload) {
  const auto datagram = net::pack_frame(header, payload, kSessionKey);
  return std::vector<std::uint8_t>(datagram.begin(),
                                   datagram.end() - net::kHmacBytes);
}

bool frame_tampered_payload() {
  auto datagram = net::pack_frame(header_with_seq(1), kPayload, kSessionKey);
  datagram[net::kHeaderBytes] ^= 0x01;
  std::deque<std::uint32_t> seen;
  return !net::unpack_frame(datagram, kSessionKey, seen).ok;
}

bool frame_tampered_mac() {
  auto datagram = net::pack_frame(header_with_seq(1), kPayload, kSessionKey);
  datagram.back() ^= 0x80;
  std::deque<std::uint32_t> seen;
  return !net::unpack_frame(datagram, kSessionKey, seen).ok;
}

bool frame_wrong_session_key() {
  const auto datagram = net::pack_frame(header_with_seq(1), kPayload, kSessionKey);
  std::deque<std::uint32_t> seen;
  const auto parse = net::unpack_frame(datagram, kOtherKey, seen);
  return !parse.ok && parse.reject_reason == "hmac mismatch";
}

bool frame_bad_magic_with_valid_mac() {
  auto header = header_with_seq(1);
  header.magic = 0x3;
  std::deque<std::uint32_t> seen;
  const auto parse = net::unpack_frame(net::pack_frame(header, kPayload, kSessionKey),
                                       kSessionKey, seen);
  return !parse.ok && parse.reject_reason == "bad magic or version";
}

bool frame_bad_version_with_valid_mac() {
  auto header = header_with_seq(1);
  header.version = 9;
  std::deque<std::uint32_t> seen;
  const auto parse = net::unpack_frame(net::pack_frame(header, kPayload, kSessionKey),
                                       kSessionKey, seen);
  return !parse.ok && parse.reject_reason == "bad magic or version";
}

bool frame_truncated_datagram() {
  const auto datagram = net::pack_frame(header_with_seq(1), kPayload, kSessionKey);
  std::vector<std::uint8_t> cut(datagram.begin(), datagram.begin() + net::kHeaderBytes);
  std::deque<std::uint32_t> seen;
  const auto parse = net::unpack_frame(cut, kSessionKey, seen);
  return !parse.ok && parse.reject_reason == "datagram shorter than header+mac";
}

bool frame_replayed_sequence() {
  const auto datagram = net::pack_frame(header_with_seq(7), kPayload, kSessionKey);
  std::deque<std::uint32_t> seen;
  if (!net::unpack_frame(datagram, kSessionKey, seen).ok) return false;
  const auto replay = net::unpack_frame(datagram, kSessionKey, seen);
  return !replay.ok && replay.reject_reason == "replay: seq already seen";
}

bool frame_sequence_below_window() {
  std::deque<std::uint32_t> seen;
  for (std::uint32_t i = 0; i < net::kReplayWindow; ++i) seen.push_back(10 + i);
  const auto datagram = net::pack_frame(header_with_seq(5), kPayload, kSessionKey);
  const auto parse = net::unpack_frame(datagram, kSessionKey, seen);
  return !parse.ok && parse.reject_reason == "replay: seq below window";
}

bool frame_payload_length_mismatch() {
  // A body whose header claims five payload bytes but carries four, re-MACed
  // so the length check is what rejects it.
  auto body = frame_body(header_with_seq(1), kPayload);
  body.pop_back();
  std::deque<std::uint32_t> seen;
  const auto parse = net::unpack_frame(remac(body), kSessionKey, seen);
  return !parse.ok && parse.reject_reason == "payloadLen mismatch";
}

net::AeadKey aead_key(std::uint8_t fill) {
  net::AeadKey key;
  key.bytes.fill(fill);
  return key;
}

net::AeadNonce aead_nonce(std::uint8_t fill) {
  net::AeadNonce nonce;
  nonce.bytes.fill(fill);
  return nonce;
}

const std::vector<std::uint8_t> kAad{'h', 'd', 'r'};
const std::vector<std::uint8_t> kPlaintext{'s', 'e', 'c', 'r', 'e', 't'};

bool open_fails(const std::vector<std::uint8_t>& sealed, const net::AeadKey& key,
                const net::AeadNonce& nonce, const std::vector<std::uint8_t>& aad) {
  std::vector<std::uint8_t> plaintext;
  return !net::aead_open(key, nonce, aad, sealed.data(), sealed.size(), plaintext) &&
         plaintext.empty();
}

bool aead_tampered_ciphertext() {
  auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  sealed[0] ^= 0x01;
  return open_fails(sealed, aead_key(1), aead_nonce(2), kAad);
}

bool aead_tampered_tag() {
  auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  sealed.back() ^= 0x01;
  return open_fails(sealed, aead_key(1), aead_nonce(2), kAad);
}

bool aead_tampered_aad() {
  const auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  return open_fails(sealed, aead_key(1), aead_nonce(2), {'h', 'd', 'X'});
}

bool aead_wrong_nonce() {
  const auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  return open_fails(sealed, aead_key(1), aead_nonce(3), kAad);
}

bool aead_wrong_key() {
  const auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  return open_fails(sealed, aead_key(4), aead_nonce(2), kAad);
}

bool aead_truncated_tag() {
  auto sealed = net::aead_seal(aead_key(1), aead_nonce(2), kAad, kPlaintext);
  sealed.resize(net::kAeadTagBytes - 1);
  return open_fails(sealed, aead_key(1), aead_nonce(2), kAad);
}

bool kill_switch_anonymous_engage() {
  admin::KillSwitch sw;
  const auto refused = sw.engage(admin::Target::game, "", "no operator", 100);
  return refused.error == admin::SwitchError::empty_operator && sw.events().empty() &&
         sw.allows(admin::Target::game);
}

bool kill_switch_unknown_target() {
  admin::KillSwitch sw;
  const auto bogus = static_cast<admin::Target>(99);
  const auto refused = sw.engage(bogus, "ops-1", "unknown field", 100);
  return !sw.allows(bogus) && refused.error == admin::SwitchError::unknown_target &&
         sw.events().empty();
}

bool kill_switch_retry_does_not_duplicate() {
  admin::KillSwitch sw;
  if (!sw.engage(admin::Target::game, "ops-1", "incident", 100).changed) return false;
  const auto retry = sw.engage(admin::Target::game, "ops-2", "retry", 101);
  return retry.ok() && !retry.changed && sw.events().size() == 1;
}

bool key_rotation_old_key_after_overlap() {
  admin::KeyRing ring{"k1", 1'000};
  const std::int64_t rotated = 2'000;
  if (!ring.rotate("k2", "ops-1", "annual", rotated).changed) return false;
  const bool inside = ring.accepts("k1", rotated + admin::kKeyOverlapSeconds - 1);
  const bool after = ring.accepts("k1", rotated + admin::kKeyOverlapSeconds);
  return inside && !after && ring.accepts("k2", rotated + admin::kKeyOverlapSeconds);
}

bool key_rotation_overlap_not_shortened() {
  admin::KeyRing ring{"k1", 1'000};
  const std::int64_t rotated = 2'000;
  if (!ring.rotate("k2", "ops-1", "annual", rotated).changed) return false;
  const auto early = ring.rotate("k3", "ops-1", "urgent", rotated + 60);
  return early.error == admin::RotationError::overlap_open && !early.changed &&
         ring.events().size() == 1 &&
         ring.accepts("k1", rotated + admin::kKeyOverlapSeconds - 1);
}

const Pattern kPatterns[] = {
    {"frame tampered payload", frame_tampered_payload},
    {"frame tampered hmac", frame_tampered_mac},
    {"frame wrong session key", frame_wrong_session_key},
    {"frame bad magic with valid mac", frame_bad_magic_with_valid_mac},
    {"frame bad version with valid mac", frame_bad_version_with_valid_mac},
    {"frame truncated datagram", frame_truncated_datagram},
    {"frame replayed sequence", frame_replayed_sequence},
    {"frame sequence below window", frame_sequence_below_window},
    {"frame payload length mismatch", frame_payload_length_mismatch},
    {"aead tampered ciphertext", aead_tampered_ciphertext},
    {"aead tampered tag", aead_tampered_tag},
    {"aead tampered aad", aead_tampered_aad},
    {"aead wrong nonce", aead_wrong_nonce},
    {"aead wrong key", aead_wrong_key},
    {"aead truncated tag", aead_truncated_tag},
    {"kill switch anonymous engage", kill_switch_anonymous_engage},
    {"kill switch unknown target", kill_switch_unknown_target},
    {"kill switch retry does not duplicate", kill_switch_retry_does_not_duplicate},
    {"key rotation old key after overlap", key_rotation_old_key_after_overlap},
    {"key rotation overlap not shortened", key_rotation_overlap_not_shortened},
};

int run() {
  int failed = 0;
  for (const auto& pattern : kPatterns) {
    const bool blocked = pattern.run();
    std::cout << (blocked ? "blocked      " : "GOT THROUGH  ") << pattern.name << "\n";
    if (!blocked) ++failed;
  }
  const int total = static_cast<int>(sizeof(kPatterns) / sizeof(kPatterns[0]));
  std::cout << "red-team suite: " << (total - failed) << "/" << total
            << " patterns blocked the attack\n";
  return failed == 0 ? 0 : 1;
}

} // namespace

int main() { return run(); }
```
