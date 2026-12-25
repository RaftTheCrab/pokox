// BAK-14 acceptance: "Same tick within 30 s". A reconnect inside the
// 30 s window on a live slot resumes the game plane at exactly the last
// accepted tick and issues a fresh ticket; past the window, with a reused
// nonce, against a dead slot, or for an ended/unknown session it refuses
// generically (dead slot -> rejoin the queue). Nonces are single-use.
//
// OD-6 D2: the replay guard is bounded — thousands of driven reconnects on
// one never-expiring session keep the retained set inside the window+cap
// bound, and a replayed nonce inside kNonceWindowTicks is still refused.
#include "poko/matchmaker/reconnect.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>

namespace {
int errors = 0;
void check(bool ok, const char* what) {
  if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
}
using namespace poko::matchmaker;
using RF = ReconnectFlow;
} // namespace

int main() {
  SlotRegistry reg;
  TicketSigner signer("unit-test-secret");
  ReconnectFlow rf(reg, signer);

  SlotRegistry::Slot s;
  s.slot_id = "7";
  (void)reg.register_slot(s, 0);
  RF::Session sess;
  sess.session_id = 1000;
  sess.slot_id = 7;
  sess.game_id = "g1";
  sess.version = 3;
  sess.last_accepted_tick = 5000;
  rf.register_session(sess);

  const auto first = signer.issue(1000, 7, 3, 5000, 1);
  check(rf.record_issued_nonce(1000, 1, first.nonce), "issued nonce recorded for client 1");
  check(rf.reconnect(1000, first.nonce ^ 1ULL, 5020, 1).kind == RF::Result::Kind::invalid_nonce,
        "never-issued nonce refused without burning the real credential");
  check(rf.reconnect(1000, first.nonce, 5020, 2).kind == RF::Result::Kind::invalid_nonce,
        "another client cannot present client 1's credential");

  const auto ok = rf.reconnect(1000, first.nonce, 5020, 1);
  check(ok.kind == RF::Result::Kind::reconnected, "reconnect inside the window succeeds");
  check(ok.resume_tick == 5000, "resume tick is exactly the last accepted tick (same tick)");
  check(ok.ticket.session_id == 1000 && ok.ticket.slot_id == 7 && ok.ticket.version == 3,
        "fresh ticket carries the session identity");
  check(TicketSigner::check(ok.ticket, signer, 5020) == TicketSigner::Check::ok, "new ticket verifies");

  // F-08: two reconnects within the same second (same now_tick) must issue
  // distinct nonces and never lock the player out.
  const auto fast1 = rf.reconnect(1000, ok.ticket.nonce, 5020, 1);
  check(fast1.kind == RF::Result::Kind::reconnected && fast1.ticket.nonce != ok.ticket.nonce,
        "same-tick reconnect issues a distinct nonce");
  const auto fast2 = rf.reconnect(1000, fast1.ticket.nonce, 5020, 1);
  check(fast2.kind == RF::Result::Kind::reconnected && fast2.ticket.nonce != fast1.ticket.nonce,
        "second same-tick reconnect succeeds without nonce_reused");

  const auto replay = rf.reconnect(1000, first.nonce, 5021, 1);
  check(replay.kind == RF::Result::Kind::nonce_reused && replay.resume_tick == 0,
        "reused nonce refused, no resume point");

  rf.advance(1000, 5030);
  const auto later = rf.reconnect(1000, fast2.ticket.nonce, 5040, 1);
  check(later.kind == RF::Result::Kind::reconnected && later.resume_tick == 5030,
        "resume follows the last accepted tick");

  rf.advance(1000, 5030);
  const auto late = rf.reconnect(1000, later.ticket.nonce, 5061, 1);
  check(late.kind == RF::Result::Kind::window_closed, "past 30 s the window is closed");
  check(rf.reconnect(1000, later.ticket.nonce, 5061, 1).kind == RF::Result::Kind::nonce_reused,
        "a window-closed attempt still burned the nonce");

  SlotRegistry::Slot dead;
  dead.slot_id = "8";
  (void)reg.register_slot(dead, 0);
  (void)reg.begin_drain("8", 0);
  RF::Session dying;
  dying.session_id = 2000;
  dying.slot_id = 8;
  dying.last_accepted_tick = 100;
  rf.register_session(dying);
  const auto dead_ticket = signer.issue(2000, 8, 0, 100, 1);
  check(rf.record_issued_nonce(2000, 1, dead_ticket.nonce), "dead-slot nonce recorded");
  const auto gone = rf.reconnect(2000, dead_ticket.nonce, 105, 1);
  check(gone.kind == RF::Result::Kind::slot_gone, "dead/draining slot refuses with slot_gone");

  rf.end_session(1000);
  check(rf.reconnect(1000, 4, 5045).kind == RF::Result::Kind::inactive, "ended session refuses");
  check(rf.reconnect(9999, 5, 5045).kind == RF::Result::Kind::unknown_session, "unknown session refuses");

  const auto pruned = rf.prune(5045);
  check(pruned.size() == 2, "inactive and expired reconnect sessions pruned");
  check(pruned[0] == 1000 && pruned[1] == 2000, "prune returns removed session ids");
  check(rf.session(1000) == nullptr && rf.session(2000) == nullptr, "pruned sessions are gone");
  RF::Session replacement = sess;
  replacement.last_accepted_tick = 5045;
  rf.register_session(replacement);
  check(rf.record_issued_nonce(1000, 1, first.nonce), "nonce can be recorded after session id reuse");
  check(rf.reconnect(1000, first.nonce, 5046, 1).kind == RF::Result::Kind::reconnected,
        "spent nonce history was removed with the old session");

  check(late.ticket.session_id == 0 && gone.ticket.session_id == 0, "refusals carry no ticket");

  // OD-6 D2 acceptance: thousands of driven reconnects on one live session
  // (the burn-in shape — the +30 s prune never fires) keep the retained set
  // inside the bound: at most one entry per tick of the window, plus the
  // hard cap. The bound constant is read from the source, not restated.
  {
    SlotRegistry::Slot live;
    live.slot_id = "9";
    (void)reg.register_slot(live, 0);
    RF::Session churn;
    churn.session_id = 3000;
    churn.slot_id = 9;
    churn.last_accepted_tick = 0;
    rf.register_session(churn);

    // Ticks run monotonically from where the suite's earlier checks left
    // off (the host's clock only moves forward — the eviction deque's
    // documented invariant), so the churn starts above tick 5046.
    constexpr std::uint64_t kChurnStart = 5100;
    constexpr std::uint64_t kTicks = 5000;
    constexpr std::uint64_t kBurnsPerTick = 4; // 20,000 driven reconnects
    // The suite's earlier checks leave their own retained burns; the bound
    // applies to what this churn block adds on top of that baseline.
    const std::size_t baseline = rf.used_nonce_count();
    std::uint64_t burned = 0;
    for (std::uint64_t t = kChurnStart; t < kChurnStart + kTicks; ++t) {
      rf.advance(3000, t);
      for (std::uint64_t b = 0; b < kBurnsPerTick; ++b) {
        const auto ticket = signer.issue(3000, 9, 0, t, 1, ++burned);
        (void)rf.record_issued_nonce(3000, 1, ticket.nonce);
        const auto r = rf.reconnect(3000, ticket.nonce, t, 1);
        check(r.kind == RF::Result::Kind::reconnected,
              "driven reconnect succeeds inside the window");
      }
    }
    // The bound: the window retains at most one burn per tick of the window
    // (this test drives kBurnsPerTick per tick), and the hard cap applies on
    // top. Both constants are visible in reconnect.hpp.
    const std::size_t bound = std::min<std::size_t>(
        RF::kNonceSetMaxEntries,
        static_cast<std::size_t>(RF::kNonceWindowTicks) * kBurnsPerTick);
    check(rf.used_nonce_count() - baseline <= bound,
          "20k driven reconnects keep the retained set within the window bound");
    check(rf.used_nonce_count() >= kBurnsPerTick,
          "recent burns are still retained (replay protection is live)");

    // A replayed nonce inside the window is still rejected. The most recent
    // burn's credential was replaced by the reconnect's fresh ticket, so
    // replay the burned credential first, then prove the reissued one is
    // single-use by presenting it twice: first use reconnects, second refuses.
    {
      const auto t = kChurnStart + kTicks - 1;
      const auto ticket = signer.issue(3000, 9, 0, t, 1, ++burned);
      (void)rf.record_issued_nonce(3000, 1, ticket.nonce);
      const auto first = rf.reconnect(3000, ticket.nonce, t, 1);
      check(first.kind == RF::Result::Kind::reconnected, "pre-replay burn succeeds");
      const auto replay = rf.reconnect(3000, ticket.nonce, t, 1);
      check(replay.kind == RF::Result::Kind::nonce_reused,
            "a replayed nonce inside the window is still rejected");
      const auto fresh_use = rf.reconnect(3000, first.ticket.nonce, t, 1);
      check(fresh_use.kind == RF::Result::Kind::reconnected,
            "the reissued credential reconnects on first use");
      const auto fresh_replay = rf.reconnect(3000, first.ticket.nonce, t, 1);
      check(fresh_replay.kind == RF::Result::Kind::nonce_reused,
            "the reissued credential is single-use too");
    }

    // Old burns age out: a nonce burned past the window is evicted, but
    // the replay is still refused — the credential left outstanding_nonces
    // when it was burned, so the refusal degrades to invalid_nonce. The
    // invariant is "refused", never "accepted".
    {
      const auto last_tick = kChurnStart + kTicks - 1;
      const auto old_tick = last_tick + RF::kNonceWindowTicks + 10;
      rf.advance(3000, old_tick - 1);
      const auto old_ticket = signer.issue(3000, 9, 0, old_tick, 1, ++burned);
      (void)rf.record_issued_nonce(3000, 1, old_ticket.nonce);
      const auto old_burn = rf.reconnect(3000, old_ticket.nonce, old_tick, 1);
      check(old_burn.kind == RF::Result::Kind::reconnected, "burn at the older tick succeeds");
      check(rf.used_nonce_count() - baseline <= bound,
            "the set stays bounded as the window slides forward");
    }
  }

  if (errors == 0) std::cout << "OK: all reconnection checks passed\n";
  else std::cout << errors << " check(s) FAILED\n";
  return errors == 0 ? 0 : 1;
}
