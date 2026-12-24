// D22-04a/b/c: the demo window's multiplayer session. A small non-blocking
// wrapper over poko::client::control::SessionClient, driven from the render
// loop — no call here ever blocks a frame for longer than one short ACK
// wait, and every network failure degrades into a retry, never a crash.
//
//   connect -> sign_in -> join -> probe own slot, then per frame: poll() for
//   SNAP broadcasts and feed 30 Hz player input on the client's OWN slot
//   fields from the D1 schema (p<k>_x / p<k>_z / p<k>_yaw; the host refuses
//   writes to other slots). A dropped socket automatically reconnects from
//   the kept (session, nonce) ticket. With no endpoint configured (empty
//   URL), the wrapper is disabled and the window runs offline exactly as
//   before.
//
// The endpoint is a full URL: ws://host[:port] or wss://host[:port] (P1
// TLS). wss rides the Schannel TLS transport with mandatory certificate and
// hostname validation, so the hosted demo Space is reachable by URL.
//
// Wire encoding for the per-player slot fields (this wrapper's contract,
// matching the 16-bit signed width the D1 schema declares):
//   p<k>_x, p<k>_z  — arena metres in centimetres (round(m * 100))
//   p<k>_yaw        — the player entity's yaw in centi-radians
//                     (round(rad * 100)); pass-through, applied exactly
//                     like a local entity's yaw on the receiving side
#ifndef POKO_SHELL_NET_DEMO_NET_CLIENT_HPP
#define POKO_SHELL_NET_DEMO_NET_CLIENT_HPP

#include "poko/client/control/session_client.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace poko::shell::net {

// Field ids of the D1 demo schema (server/host kDemoSchemaText): ids 1-4 are
// the shared demo fields, the four player slots start at id 5 with four
// fields per slot — p1_x, p1_z, p1_yaw, p1_score, p2_x, ...
inline constexpr std::uint32_t kFirstSlotFieldId = 5;
inline constexpr std::uint32_t kFieldsPerSlot = 4;
inline constexpr std::uint32_t kMaxSlots = 4;

// The slot fields a client in player slot k (1-based) may write.
struct SlotFields {
  std::uint32_t x = 0;
  std::uint32_t z = 0;
  std::uint32_t yaw = 0;
};

[[nodiscard]] inline SlotFields slot_fields(std::uint32_t player_slot) {
  const std::uint32_t base = kFirstSlotFieldId + (player_slot - 1) * kFieldsPerSlot;
  return SlotFields{base, base + 1, base + 2};
}

// "SNAP <tick> <hash> <n> <id>=<value> ..." — the host's committed-tick
// broadcast, identical for every client. Slot k's world state lives in the
// p<k>_* fields; centimetres and centi-radians, per the encoding above.
struct SnapState {
  std::uint64_t tick = 0;
  bool valid = false;
  std::vector<std::int64_t> slot_x;    // per player slot, 0-based index
  std::vector<std::int64_t> slot_z;
  std::vector<std::int64_t> slot_yaw;

  [[nodiscard]] std::size_t slot_count() const { return slot_x.size(); }
};

// Decodes one SNAP text payload into per-slot state. Pure: no I/O, no
// globals, so the SNAP grammar has a unit-testable seam. Grows the slot
// vectors as the snapshot covers more slots; keeps earlier slot values.
void parse_snap(const std::string& snap_text, SnapState* out);

class DemoNetClient {
public:
  // endpoint_url empty -> disabled; the window never touches the network.
  // uid must be stable for this process and unique per window: the host
  // keys seats by user id, so two windows sharing a uid would share one
  // player slot.
  DemoNetClient(std::string endpoint_url, std::string uid)
      : endpoint_(std::move(endpoint_url)), uid_(std::move(uid)),
        enabled_(!endpoint_.empty()) {}

  DemoNetClient(const DemoNetClient&) = delete;
  DemoNetClient& operator=(const DemoNetClient&) = delete;

  [[nodiscard]] bool enabled() const noexcept { return enabled_; }
  // The player slot this client owns (1-based), or 0 until the probe lands.
  // Probed, not read from a reply: the JOIN reply carries the platform slot,
  // but D1 ownership keys on the authority client id, which no reply names.
  [[nodiscard]] std::uint32_t own_slot() const noexcept { return own_slot_; }

  // Pumps the connection once per frame. Never blocks longer than one short
  // ACK wait; steps through connect -> sign_in -> join -> slot probe as the
  // socket allows, absorbs SNAP broadcasts, and reconnects automatically
  // when the socket dies.
  void pump();

  // Queues this frame's player input (metres / metres / radians). Sent on
  // the client's own slot fields at 30 Hz while live; held while offline so
  // the newest input goes out the moment the session is back.
  void send_player_input(float x_m, float z_m, float yaw_rad);

  // The newest committed snapshot, decoded into per-slot world state.
  [[nodiscard]] const SnapState& snapshot() const noexcept { return snap_; }

  [[nodiscard]] const std::string& status_line() const noexcept { return status_; }

  // Best-effort LEAVE on the way out (bounded wait, safe when offline).
  void shutdown();

private:
  enum class Phase { Connecting, SigningIn, Joining, Probing, Live, Recovering };

  void transition(Phase next);
  bool try_connect();
  void probe_next_slot();

  poko::client::control::SessionClient session_;
  std::string endpoint_; // full ws:// or wss:// URL
  std::string uid_;
  bool enabled_ = false;
  Phase phase_ = Phase::Connecting;
  std::uint32_t backoff_frames_ = 0;
  std::uint32_t probe_slot_ = 1;
  std::uint32_t own_slot_ = 0;
  std::uint64_t last_input_frame_ = 0;
  std::uint64_t frames_ = 0;
  float pending_x_ = 0.0f;
  float pending_z_ = 0.0f;
  float pending_yaw_ = 0.0f;
  bool input_dirty_ = false;
  SnapState snap_;
  std::string status_ = "offline";
};

} // namespace poko::shell::net

#endif // POKO_SHELL_NET_DEMO_NET_CLIENT_HPP
