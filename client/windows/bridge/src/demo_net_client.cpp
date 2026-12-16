#include "poko/shell/net/demo_net_client.hpp"

#include <cmath>
#include <cstdio>
#include <exception>
#include <string>

namespace poko::shell::net {
namespace {

// Per-frame ACK waits are capped well under a frame budget so the render
// loop stays smooth even when the host is slow.
constexpr int kVerbTimeoutMs = 100;
// Frames to wait after a failed connect attempt before trying again (60 fps
// frames: 180 frames ~= 3 s).
constexpr std::uint32_t kRetryFrames = 180;
// Frames to wait after a live socket dies before the first reconnect try.
constexpr std::uint32_t kRecoverFrames = 30;
// Frames a probe INPUT may sit unanswered before the socket is treated as
// dead (the ACK normally lands in a few milliseconds).
constexpr int kProbeTimeoutMs = 100;
// INPUT feeds at 30 Hz: at 60 fps, one send every other frame.
constexpr std::uint64_t kInputFrameGap = 2;

std::int32_t to_centimetres(float metres) {
  return static_cast<std::int32_t>(std::lround(metres * 100.0f));
}

std::int32_t to_centiradians(float radians) {
  return static_cast<std::int32_t>(std::lround(radians * 100.0f));
}

} // namespace

void parse_snap(const std::string& snap_text, SnapState* out) {
  // "SNAP <tick> <hash> <n> <id>=<value> ...": ids ascending, so slot k's
  // stats sit at field ids 5+(k-1)*4 .. 8+(k-1)*4 (x, z, yaw, score). Junk
  // tokens are skipped, never fatal — a snapshot with a field this client
  // does not know still renders the slots it does.
  std::size_t pos = 0;
  const auto next_word = [&snap_text, &pos]() {
    while (pos < snap_text.size() && snap_text[pos] == ' ') ++pos;
    const std::size_t begin = pos;
    while (pos < snap_text.size() && snap_text[pos] != ' ') ++pos;
    return snap_text.substr(begin, pos - begin);
  };
  if (next_word() != "SNAP") return;
  const std::string tick_word = next_word();
  if (tick_word.empty()) return;
  std::uint64_t tick = 0;
  try {
    tick = std::stoull(tick_word);
  } catch (const std::exception&) {
    return; // malformed tick: nothing trustworthy in this snapshot
  }
  const std::string count_word = next_word();
  (void)next_word(); // projected hash: same for every client, not needed here
  std::size_t field_count = 0;
  try {
    field_count = std::stoul(count_word);
  } catch (const std::exception&) {
    return;
  }
  bool touched = false;
  for (std::size_t i = 0; i < field_count; ++i) {
    const std::string pair = next_word();
    if (pair.empty()) break;
    const auto eq = pair.find('=');
    if (eq == std::string::npos) continue;
    std::uint32_t field_id = 0;
    std::int64_t value = 0;
    try {
      field_id = std::stoul(pair.substr(0, eq));
      value = std::stoll(pair.substr(eq + 1));
    } catch (const std::exception&) {
      continue;
    }
    if (field_id < kFirstSlotFieldId) continue;
    const std::size_t slot = (field_id - kFirstSlotFieldId) / kFieldsPerSlot;
    const std::size_t stat = (field_id - kFirstSlotFieldId) % kFieldsPerSlot;
    if (slot >= kMaxSlots || stat >= 3) continue; // stat 3 is the per-slot score
    if (out->slot_x.size() <= slot) {
      out->slot_x.resize(slot + 1, 0);
      out->slot_z.resize(slot + 1, 0);
      out->slot_yaw.resize(slot + 1, 0);
    }
    switch (stat) {
      case 0: out->slot_x[slot] = value; break;
      case 1: out->slot_z[slot] = value; break;
      case 2: out->slot_yaw[slot] = value; break;
      default: break;
    }
    touched = true;
  }
  if (touched) {
    out->tick = tick;
    out->valid = true;
  }
}

void DemoNetClient::transition(Phase next) {
  phase_ = next;
  switch (next) {
    case Phase::Connecting: status_ = "connecting"; break;
    case Phase::SigningIn:  status_ = "signing in"; break;
    case Phase::Joining:    status_ = "joining"; break;
    case Phase::Probing:    status_ = "claiming slot"; break;
    case Phase::Live:       status_ = "live"; break;
    case Phase::Recovering: status_ = "reconnecting"; break;
  }
}

bool DemoNetClient::try_connect() {
  try {
    // A short timeout so a dead host costs one frame, not one session. The
    // endpoint is the full URL: wss rides TLS with mandatory certificate
    // and hostname validation, ws rides the plain socket.
    session_.connect_url(endpoint_, /*timeout_ms=*/250);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "demo net: connect failed: %s\n", e.what());
    backoff_frames_ = kRetryFrames;
    return false;
  }
  return true;
}

void DemoNetClient::probe_next_slot() {
  // Claim the seat by probe: an INPUT on a slot the host does not let this
  // client write comes back "ACK discarded" without side effects, and the
  // slot that answers "ACK accepted" is this client's own. The probe writes
  // 0, so the claimed slot's pose stays exactly at its initial value until
  // the first live INPUT moves it.
  const SlotFields fields = slot_fields(probe_slot_);
  const std::string ack = session_.send_input(fields.x, 0, kProbeTimeoutMs);
  if (ack == "ACK accepted " + std::to_string(fields.x)) {
    own_slot_ = probe_slot_;
    transition(Phase::Live);
    std::fprintf(stderr, "demo net: claimed player slot %u\n", own_slot_);
    return;
  }
  if (!session_.connected()) {
    // The ACK never came because the socket died (timeout leaves no
    // last_error). Recover before probing further — the slot order here is
    // not evidence about the seat.
    transition(Phase::Recovering);
    backoff_frames_ = kRecoverFrames;
    return;
  }
  if (probe_slot_ < kMaxSlots) {
    ++probe_slot_;
    return;
  }
  // All four slots refused: the session is broken (host restarted under a
  // stale ticket, etc.). A fresh JOIN rebuilds a seat.
  transition(Phase::Joining);
}

void DemoNetClient::pump() {
  if (!enabled_) return;
  ++frames_;

  switch (phase_) {
    case Phase::Connecting: {
      if (backoff_frames_ > 0) {
        --backoff_frames_;
        return;
      }
      if (!try_connect()) return;
      transition(Phase::SigningIn);
      return;
    }

    case Phase::SigningIn: {
      const std::string reply = session_.sign_in(uid_, kVerbTimeoutMs);
      if (reply.rfind("OK ", 0) != 0) return; // stay; the next pump retries
      transition(Phase::Joining);
      return;
    }

    case Phase::Joining: {
      const std::string reply = session_.join("demo-window-join", kVerbTimeoutMs);
      if (reply.rfind("OK ", 0) != 0) return;
      backoff_frames_ = 0;
      probe_slot_ = 1;
      own_slot_ = 0;
      transition(Phase::Probing);
      return;
    }

    case Phase::Probing: {
      probe_next_slot();
      return;
    }

    case Phase::Recovering: {
      if (backoff_frames_ > 0) {
        --backoff_frames_;
        return;
      }
      // The kept (session, nonce) ticket is the credential: present it on a
      // fresh socket and the seat (and its state) is restored.
      if (!try_connect()) return;
      const std::string reply = session_.sign_in(uid_, kVerbTimeoutMs);
      if (reply.rfind("OK ", 0) != 0) return;
      const std::string re = session_.reconnect(session_.ticket().session_id,
                                                session_.ticket().nonce, kVerbTimeoutMs);
      if (re.rfind("OK ", 0) != 0) {
        // The seat is gone (expired, or the host restarted): a fresh JOIN
        // degrades into a new session instead of being stuck offline.
        transition(Phase::Joining);
        return;
      }
      own_slot_ = probe_slot_; // the reconnect restored this client's own seat
      backoff_frames_ = 0;
      transition(Phase::Live);
      return;
    }

    case Phase::Live: {
      // Flush any queued input first so the snapshot after it reflects it.
      if (input_dirty_) send_player_input(pending_x_, pending_z_, pending_yaw_);
      const std::string snap = session_.poll(0);
      if (!snap.empty()) parse_snap(snap, &snap_);
      if (!session_.connected()) {
        // Socket died mid-frame: keep the ticket and recover on the next
        // pumps.
        transition(Phase::Recovering);
        backoff_frames_ = kRecoverFrames;
      }
      return;
    }
  }
}

void DemoNetClient::send_player_input(float x_m, float z_m, float yaw_rad) {
  pending_x_ = x_m;
  pending_z_ = z_m;
  pending_yaw_ = yaw_rad;
  if (!enabled_) return;
  if (phase_ != Phase::Live || own_slot_ == 0) {
    input_dirty_ = true; // held until the session is back
    return;
  }
  if (frames_ - last_input_frame_ < kInputFrameGap) {
    input_dirty_ = true; // within the 30 Hz window; flush on the next frame
    return;
  }
  input_dirty_ = false;
  last_input_frame_ = frames_;
  const SlotFields fields = slot_fields(own_slot_);
  (void)session_.send_input(fields.x, to_centimetres(x_m), 0);
  (void)session_.send_input(fields.z, to_centimetres(z_m), 0);
  (void)session_.send_input(fields.yaw, to_centiradians(yaw_rad), 0);
}

void DemoNetClient::shutdown() {
  if (!enabled_ || !session_.joined()) return;
  (void)session_.send_leave(kVerbTimeoutMs);
}

} // namespace poko::shell::net
