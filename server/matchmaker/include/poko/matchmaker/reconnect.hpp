// BAK-14: reconnection flow (spec 07 "Reconnection"; queue row BAK-14
// acceptance "Same tick within 30 s").
//
// Spec 07: "Within 30 s, a client presents sessionId and nonce. If the
// session and player slot still exist, a new ticket is issued and the
// game plane resumes from the last accepted tick. If the slot died, rejoin
// the queue. No cross-slot state migration in v1." Anti-abuse: "Reconnect
// nonces are single-use." API: "All authenticated and idempotent via
// requestId."
//
// This module is the Worker-side reconnection gate over BAK-09's tickets
// and BAK-11's registry (in-process mirror, same arrangement as
// BAK-02/10/11/12/13). "Same tick within 30 s" is proven as a resumption
// property: the reconnecting player's view resumes at exactly the last
// accepted tick recorded for the session — never a rewound or advanced
// tick — whenever the reconnect lands inside the 30 s window on the same
// slot. No cross-slot state migration: a reconnect against a dead or
// different slot is refused, and the queue path (BAK-10) is the only
// fallback.
#pragma once

#include "poko/matchmaker/allocator.hpp"   // TicketSigner
#include "poko/matchmaker/slot_registry.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace poko::matchmaker {

class ReconnectFlow {
public:
  static constexpr std::uint64_t kReconnectWindowTicks = 30; // "Within 30 s"

  // OD-6 D2: the replay guard is a sliding window, not erase-on-session-end —
  // a session that stays live (the burn-in shape: all bots share one
  // slot-session) must not grow the set without bound. Every burn evicts
  // entries older than kNonceWindowTicks, and a hard entry cap bounds
  // rates that out-run the window. The window covers the longest replay
  // exposure — ticket validity (kValidityTicks = 30) plus the +30 s session
  // prune window — with 2x margin. Past the window a replayed nonce is
  // still refused (it left outstanding_nonces when burned, so it fails the
  // outstanding check as invalid_nonce), so eviction never turns a refusal
  // into an acceptance; only the refusal's classification degrades.
  // Steady-state size is rate x window: at the run-6 churn (~3 reconnects/s
  // per host) that is ~360 nodes (~17 KB) instead of 40,000 (~2.2 MB) and
  // growing. The cap binds only above ~546 burns/s sustained (65536/120),
  // far past the legitimate ceiling of kMaxPlayersPerSlot burns per tick;
  // worst-case retained memory is ~65536 x 48 B set nodes plus the burn-order
  // deque, ~4.7 MB, flat.
  static constexpr std::uint64_t kNonceWindowTicks = 120;
  static constexpr std::size_t kNonceSetMaxEntries = 65536;

  struct Session {
    std::uint32_t session_id = 0;
    std::uint32_t slot_id = 0;
    std::string game_id;
    std::uint32_t version = 0;
    std::uint64_t last_accepted_tick = 0; // the game plane's resume point
    bool active = true;                   // a departed player ends the session
    std::uint64_t nonce_seq = 0;          // monotonic salt so same-tick reconnects never collide
    std::map<std::uint32_t, std::uint64_t> outstanding_nonces; // client id -> latest issued credential
  };

  struct Result {
    enum class Kind : std::uint8_t {
      reconnected,        // new ticket issued; resume at last_accepted_tick
      unknown_session,    // generic refusal (never says which part failed)
      window_closed,      // past the 30 s window
      slot_gone,          // slot dead/draining: rejoin the queue
      invalid_nonce,
      nonce_reused,
      inactive
    };
    Kind kind = Kind::unknown_session;
    TicketSigner::Ticket ticket{};      // valid when kind == reconnected
    // M36: this is whatever unit the caller passed to advance() and
    // register_session() — server/host passes SECONDS, while the game
    // plane counts authority ticks at tick_hz. Convert before using it as
    // a game-plane tick.
    std::uint64_t resume_tick = 0;      // same unit as last_accepted_tick
  };

  ReconnectFlow(SlotRegistry& registry, const TicketSigner& signer)
      : registry_(registry), signer_(signer) {}

  void register_session(const Session& s) { sessions_[s.session_id] = s; }

  // Record the opaque credential handed to one authority client. A client
  // has at most one outstanding reconnect nonce; reissuing replaces it.
  [[nodiscard]] bool record_issued_nonce(std::uint32_t session_id, std::uint32_t client_id,
                                         std::uint64_t nonce) {
    const auto it = sessions_.find(session_id);
    if (it == sessions_.end() || !it->second.active || client_id == 0 || nonce == 0) return false;
    it->second.outstanding_nonces[client_id] = nonce;
    return true;
  }

  [[nodiscard]] std::size_t used_nonce_count() const { return used_nonces_.size(); }

  [[nodiscard]] const Session* session(std::uint32_t session_id) const {
    auto it = sessions_.find(session_id);
    return it == sessions_.end() ? nullptr : &it->second;
  }

  // Remove sessions whose reconnect window is over, together with their
  // outstanding and spent credentials. Return their ids so the host can
  // release reserved seats and erase its matching session state.
  [[nodiscard]] std::vector<std::uint32_t> prune(std::uint64_t now_tick) {
    std::vector<std::uint32_t> removed;
    for (auto it = sessions_.begin(); it != sessions_.end();) {
      const bool expired = !it->second.active ||
                           now_tick > it->second.last_accepted_tick + kReconnectWindowTicks;
      if (!expired) {
        ++it;
        continue;
      }
      const std::uint32_t session_id = it->first;
      erase_used_nonces(session_id);
      it = sessions_.erase(it);
      removed.push_back(session_id);
    }
    return removed;
  }

  // POST /match/reconnect: sessionId + single-use nonce inside 30 s.
  // Fail-closed in order: session exists and is active, nonce single-use,
  // window, slot alive — only then a new ticket and the resume tick. The
  // client id keeps the reissued nonce distinct from other players' tickets.
  [[nodiscard]] Result reconnect(std::uint32_t session_id, std::uint64_t nonce, std::uint64_t now_tick,
                                 std::uint32_t client_id = 0) {
    Result r;
    const auto session_it = sessions_.find(session_id);
    if (session_it == sessions_.end()) return r; // generic: unknown session
    Session& s = session_it->second;
    if (!s.active) { r.kind = Result::Kind::inactive; return r; }

    const auto key = NonceKey{session_id, nonce};
    if (used_nonces_.count(key)) { r.kind = Result::Kind::nonce_reused; return r; }

    const auto outstanding = s.outstanding_nonces.find(client_id);
    if (client_id == 0 || outstanding == s.outstanding_nonces.end() || outstanding->second != nonce) {
      r.kind = Result::Kind::invalid_nonce;
      return r;
    }

    // A valid presented credential is single-use even when the window or
    // slot check fails. Invalid attacker-chosen values are never retained.
    // OD-6 D2: the burn stamps the caller's tick (the same clock the
    // reconnect window and prune already run on) and one eviction pass
    // keeps the set inside the window and the hard cap.
    s.outstanding_nonces.erase(outstanding);
    used_nonces_.insert(key);
    used_nonce_order_.emplace_back(key, now_tick);
    evict_used_nonces(now_tick);

    if (now_tick > s.last_accepted_tick + kReconnectWindowTicks) {
      r.kind = Result::Kind::window_closed;
      return r;
    }

    const auto* slot = registry_.find(std::to_string(s.slot_id));
    if (!slot || (slot->state != SlotRegistry::State::ready && slot->state != SlotRegistry::State::full)) {
      r.kind = Result::Kind::slot_gone; // "if the slot died, rejoin the queue"
      return r;
    }

    r.kind = Result::Kind::reconnected;
    r.resume_tick = s.last_accepted_tick; // same tick: the plane resumes exactly here
    do {
      ++s.nonce_seq;
      r.ticket = signer_.issue(s.session_id, s.slot_id, s.version, now_tick, client_id, s.nonce_seq);
    } while (r.ticket.nonce == 0 || used_nonces_.count(NonceKey{session_id, r.ticket.nonce}) != 0);
    s.outstanding_nonces[client_id] = r.ticket.nonce;
    return r;
  }

  // The game plane accepted a new tick for the session (advances the
  // resume point for the next reconnect).
  void advance(std::uint32_t session_id, std::uint64_t accepted_tick) {
    auto it = sessions_.find(session_id);
    if (it != sessions_.end()) it->second.last_accepted_tick = accepted_tick;
  }

  // Player departure ends the session (a reconnect then refuses).
  void end_session(std::uint32_t session_id) {
    auto it = sessions_.find(session_id);
    if (it != sessions_.end()) it->second.active = false;
  }

private:
  struct NonceKey {
    std::uint32_t session_id = 0;
    std::uint64_t nonce = 0;
    [[nodiscard]] bool operator<(const NonceKey& other) const {
      return session_id != other.session_id ? session_id < other.session_id : nonce < other.nonce;
    }
  };

  void erase_used_nonces(std::uint32_t session_id) {
    auto it = used_nonces_.lower_bound(NonceKey{session_id, 0});
    while (it != used_nonces_.end() && it->session_id == session_id) it = used_nonces_.erase(it);
    // Drop the matching burn-order entries too: a stale deque entry must not
    // evict a fresh burn of the same key (session ids are reused). Prune is
    // rare — session expiry only — so the O(n) pass costs nothing steady-state.
    used_nonce_order_.erase(std::remove_if(used_nonce_order_.begin(), used_nonce_order_.end(),
                                           [session_id](const auto& entry) {
                                             return entry.first.session_id == session_id;
                                           }),
                            used_nonce_order_.end());
  }

  // OD-6 D2: one pass per burn, no timer. The deque is in burn order and the
  // caller's tick is monotonic, so the front is always the oldest entry:
  // first everything at or before the window cutoff pops, then — only when
  // the set is at the hard cap — the oldest survivors pop regardless of age.
  // Entries already erased from the set by a session prune surface here as
  // stale fronts and are simply popped.
  void evict_used_nonces(std::uint64_t now_tick) {
    const std::uint64_t cutoff = now_tick >= kNonceWindowTicks ? now_tick - kNonceWindowTicks : 0;
    while (!used_nonce_order_.empty()) {
      const bool expired = used_nonce_order_.front().second <= cutoff;
      if (!expired && used_nonces_.size() < kNonceSetMaxEntries) break;
      (void)used_nonces_.erase(used_nonce_order_.front().first);
      used_nonce_order_.pop_front();
    }
  }

  SlotRegistry& registry_;
  const TicketSigner& signer_;
  std::map<std::uint32_t, Session> sessions_;
  std::set<NonceKey> used_nonces_;
  // Burn order (key, burned-at tick) behind used_nonces_: FIFO eviction
  // without scanning the set. Holds at most the live entries plus a bounded
  // residue of pruned ones that surface and pop on later evictions.
  std::deque<std::pair<NonceKey, std::uint64_t>> used_nonce_order_;
};

} // namespace poko::matchmaker
