// IDN-08: signing-key rotation with the one-hour overlap (spec 17 SEV0
// sequence "key rotation with 1 h overlap"; decision log "Key rotation":
// annual or on incident, 1 h overlap, never "no rotation"). The ring tracks
// key ids and their signing windows, not the secret material: the secret
// store (KV/Postgres) maps an id to its bytes, so this layer can be replayed
// on caller-supplied time like the kill switch.
//
// One key signs at a time. rotate() makes the next key the signing key and
// keeps the previous one verifying until exactly one hour later, so work
// signed just before the rotation stays valid through the overlap; after
// that instant the old id is refused. Verification fails closed: an unknown
// id, a key whose activation is in the future, or a retired id accepts
// nothing. Every rotation is an audited event with an operator and a reason,
// and a second rotation inside an open overlap is refused rather than
// silently shortening the window the first rotation promised.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::admin {

// The overlap the decision log fixes: one hour, no more and no less.
inline constexpr std::int64_t kKeyOverlapSeconds = 3600;

enum class KeyState : std::uint8_t {
  pending,  // activated in the future: accepts nothing yet
  signing,  // the key new work is signed with
  retiring, // still verifying inside the overlap
  retired,  // overlap over: accepts nothing
};

std::string_view name(KeyState state);

struct KeyVersion {
  std::string id;
  std::int64_t activated_at = 0;       // start of the signing window
  std::int64_t stopped_signing_at = 0; // start of the overlap; 0 while signing
  std::int64_t retires_at = 0;         // end of the overlap; 0 while signing
  KeyState state = KeyState::signing;  // state at the time of the snapshot
};

enum class RotationError : std::uint8_t {
  none,
  empty_key,
  duplicate_key,
  empty_operator,
  empty_reason,
  clock_regressed,
  overlap_open,
};

std::string_view name(RotationError error);
std::string_view operator_explanation(RotationError error);

struct RotationEvent {
  std::uint64_t sequence = 0;
  std::string previous; // empty for the first key: there was nothing to retire
  std::string next;
  std::string actor;
  std::string reason;
  std::int64_t at = 0;
  std::int64_t overlap_ends = 0; // at + kKeyOverlapSeconds; 0 for the first key
};

struct RotationResult {
  RotationError error = RotationError::none;
  RotationEvent event;  // the appended event when changed
  bool changed = false; // false when the rotation was refused

  [[nodiscard]] bool ok() const { return error == RotationError::none; }
};

// Shared by the Worker and the admin endpoint: hold one ring, pass it by
// reference. An empty ring (empty initial id) accepts nothing and can be
// bootstrapped by the first rotate().
class KeyRing {
public:
  KeyRing(std::string signing_key, std::int64_t activated_at) {
    if (!signing_key.empty()) {
      keys_.push_back(KeyVersion{std::move(signing_key), activated_at, 0, 0, KeyState::signing});
    }
  }

  KeyRing(const KeyRing&) = delete;
  KeyRing& operator=(const KeyRing&) = delete;

  // Starts signing with `next_key` and moves the current signing key into its
  // one-hour overlap. Refused, and nothing recorded, when the id is empty or
  // was used before, when the operator or reason is missing, when the time is
  // older than the last rotation or the current key's activation, or when an
  // overlap is still open.
  RotationResult rotate(std::string_view next_key, std::string_view actor,
                        std::string_view reason, std::int64_t now) {
    std::lock_guard lock(mutex_);
    if (next_key.empty()) return {RotationError::empty_key, {}, false};
    if (actor.empty()) return {RotationError::empty_operator, {}, false};
    if (reason.empty()) return {RotationError::empty_reason, {}, false};
    for (const auto& key : keys_) {
      if (key.id == next_key) return {RotationError::duplicate_key, {}, false};
    }
    if (clock_regressed(now)) return {RotationError::clock_regressed, {}, false};
    if (overlap_open(now)) return {RotationError::overlap_open, {}, false};

    RotationEvent event;
    event.sequence = next_sequence_++;
    event.actor = std::string(actor);
    event.reason = std::string(reason);
    event.at = now;
    if (!keys_.empty()) {
      KeyVersion& previous = keys_.back();
      previous.stopped_signing_at = now;
      previous.retires_at = now + kKeyOverlapSeconds;
      event.previous = previous.id;
      event.overlap_ends = previous.retires_at;
    } else {
      event.overlap_ends = 0;
    }
    event.next = std::string(next_key);
    keys_.push_back(KeyVersion{event.next, now, 0, 0, KeyState::signing});
    events_.push_back(event);

    RotationResult result;
    result.event = event;
    result.changed = true;
    return result;
  }

  // True when a signature carrying `key_id` may be accepted at `now`: the
  // key has activated and, if it is retiring, the overlap has not ended.
  [[nodiscard]] bool accepts(std::string_view key_id, std::int64_t now) const {
    std::lock_guard lock(mutex_);
    for (const auto& key : keys_) {
      if (key.id != key_id) continue;
      if (now < key.activated_at) return false;
      if (key.retires_at != 0 && now >= key.retires_at) return false;
      return true;
    }
    return false; // unknown id: fail closed
  }

  // The key new work is signed with at `now`; nothing before the first key
  // activates. During an overlap this is the newer key.
  [[nodiscard]] std::optional<std::string> signing_key(std::int64_t now) const {
    std::lock_guard lock(mutex_);
    for (auto it = keys_.rbegin(); it != keys_.rend(); ++it) {
      if (it->activated_at > now) continue;
      if (it->stopped_signing_at != 0 && now >= it->stopped_signing_at) continue;
      return it->id;
    }
    return std::nullopt;
  }

  // Snapshot with each key's state at `now`, in activation order.
  [[nodiscard]] std::vector<KeyVersion> keys(std::int64_t now) const {
    std::lock_guard lock(mutex_);
    std::vector<KeyVersion> snapshot = keys_;
    for (auto& key : snapshot) key.state = state_at(key, now);
    return snapshot;
  }

  [[nodiscard]] std::vector<RotationEvent> events() const {
    std::lock_guard lock(mutex_);
    return events_;
  }

private:
  static KeyState state_at(const KeyVersion& key, std::int64_t now) {
    if (now < key.activated_at) return KeyState::pending;
    if (key.stopped_signing_at == 0) return KeyState::signing;
    if (now < key.retires_at) return KeyState::retiring;
    return KeyState::retired;
  }

  bool clock_regressed(std::int64_t now) const {
    if (!events_.empty() && now < events_.back().at) return true;
    return !keys_.empty() && now < keys_.back().activated_at;
  }

  bool overlap_open(std::int64_t now) const {
    for (const auto& key : keys_) {
      if (key.retires_at != 0 && now < key.retires_at) return true;
    }
    return false;
  }

  mutable std::mutex mutex_;
  std::vector<KeyVersion> keys_;
  std::vector<RotationEvent> events_;
  std::uint64_t next_sequence_ = 1;
};

inline std::string_view name(KeyState state) {
  switch (state) {
    case KeyState::pending: return "pending";
    case KeyState::signing: return "signing";
    case KeyState::retiring: return "retiring";
    case KeyState::retired: return "retired";
  }
  return "unknown";
}

inline std::string_view name(RotationError error) {
  switch (error) {
    case RotationError::none: return "none";
    case RotationError::empty_key: return "empty_key";
    case RotationError::duplicate_key: return "duplicate_key";
    case RotationError::empty_operator: return "empty_operator";
    case RotationError::empty_reason: return "empty_reason";
    case RotationError::clock_regressed: return "clock_regressed";
    case RotationError::overlap_open: return "overlap_open";
  }
  return "unknown";
}

inline std::string_view operator_explanation(RotationError error) {
  switch (error) {
    case RotationError::none: return "the rotation was recorded";
    case RotationError::empty_key:
      return "a key id is required; the ring records ids, never secret material";
    case RotationError::duplicate_key:
      return "that key id was used before; ids are never reused, even after retirement";
    case RotationError::empty_operator:
      return "an operator identity is required; rotations are audited";
    case RotationError::empty_reason:
      return "a reason is required; every rotation is kept as a record";
    case RotationError::clock_regressed:
      return "the supplied time is older than the last rotation or the current key's activation";
    case RotationError::overlap_open:
      return "the previous key is still inside its one-hour overlap; "
             "rotate again once it retires";
  }
  return "unknown";
}

} // namespace poko::admin
