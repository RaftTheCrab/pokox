#include "poko/client/offline_mode.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::client;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "CLI-07 failed: " << message << '\n';
    std::exit(1);
  }
}

PendingEvent ev(std::string key, PendingKind kind, std::string game, std::uint64_t at) {
  PendingEvent e;
  e.idem_key = std::move(key);
  e.kind = kind;
  e.game_id = std::move(game);
  e.created_at = at;
  e.payload = "p";
  return e;
}
}  // namespace

int main() {
  // Acceptance: zero Pokoins offline, in both offline modes, for any amount.
  for (Connectivity mode : {Connectivity::offline_signed_in, Connectivity::guest}) {
    OfflineSession s(mode);
    for (std::int64_t amount : {std::int64_t{1}, std::int64_t{-1}, std::int64_t{1'000'000}, std::int64_t{0}}) {
      check(s.request_pokoins(amount) == OfflineError::pokoins_offline, "Pokoins moved offline");
    }
    check(s.place_market_order() == OfflineError::market_read_only, "market order offline");
  }
  OfflineSession live(Connectivity::online);
  check(live.request_pokoins(10) == OfflineError::none, "online Pokoin request refused");

  // Launch policy.
  OfflineSession off(Connectivity::offline_signed_in);
  check(off.can_launch(/*multiplayer=*/true, true) == OfflineError::multiplayer_offline, "multiplayer offline");
  check(off.can_launch(false, /*downloaded=*/false) == OfflineError::game_not_downloaded, "undownloaded game launched");
  check(off.can_launch(false, true) == OfflineError::none, "downloaded single-player refused");

  // Guest has no account saves but may queue reports.
  OfflineSession guest(Connectivity::guest);
  check(guest.queue(ev("g-s", PendingKind::save, "g1", 1)) == OfflineError::guest_no_account_saves,
        "guest account save queued");
  check(guest.queue(ev("g-r", PendingKind::report, "g1", 1)) == OfflineError::none, "guest report refused");

  // Queue rules.
  check(off.queue(ev("", PendingKind::save, "g1", 1)) == OfflineError::empty_idem_key, "empty idem key queued");
  check(off.queue(ev("k1", PendingKind::save, "g1", 100)) == OfflineError::none, "save refused");
  check(off.queue(ev("k1", PendingKind::save, "g1", 101)) == OfflineError::duplicate_idem_key, "duplicate idem key queued");
  check(off.queue(ev("k2", PendingKind::report, "g2", 102)) == OfflineError::none, "report refused");
  check(off.queue(ev("k3", PendingKind::save, "g3", 103)) == OfflineError::none, "second save refused");
  check(off.queue(ev("k4", PendingKind::achievement_progress, "g1", 104)) == OfflineError::none,
        "achievement progress refused");
  check(off.pending_save_games() == std::set<std::string>{"g1", "g3"}, "pending-sync markers wrong");

  // Original timestamps and order survive to the outbound batch.
  auto out = off.outbound();
  check(out.size() == 4 && out[0].idem_key == "k1" && out[0].created_at == 100 &&
            out[3].idem_key == "k4" && out[3].created_at == 104,
        "outbound order or timestamps changed");

  // Sync refused while still offline; nothing leaves the queue.
  SyncReport report;
  check(off.apply_sync({ServerVerdict::accepted}, report) == OfflineError::not_online, "sync while offline");
  check(off.pending_count() == 4, "offline sync drained the queue");

  // Reconnect: accepted, rejected, server wins (save conflict), accepted.
  off.set_mode(Connectivity::online);
  check(off.apply_sync({ServerVerdict::accepted, ServerVerdict::rejected, ServerVerdict::server_wins,
                        ServerVerdict::accepted},
                       report) == OfflineError::none,
        "sync refused online");
  check(report.accepted == 2 && report.rejected == 1 && report.server_wins == 1, "sync counts wrong");
  check(report.overwritten_games == std::vector<std::string>{"g3"}, "server did not win the save conflict");
  check(off.pending_count() == 0, "queue not drained");
  // A synced idem key can be used again for a new event.
  check(off.queue(ev("k1", PendingKind::save, "g1", 200)) == OfflineError::none, "synced key not released");

  // Partial verdict list drains only what was ruled on.
  off.set_mode(Connectivity::offline_signed_in);
  check(off.queue(ev("k5", PendingKind::report, "g1", 201)) == OfflineError::none, "queue after sync refused");
  off.set_mode(Connectivity::online);
  check(off.apply_sync({ServerVerdict::accepted}, report) == OfflineError::none, "partial sync refused");
  check(off.pending_count() == 1 && off.outbound()[0].idem_key == "k5", "partial sync drained too much");

  // 1,000-event cap.
  OfflineSession full(Connectivity::offline_signed_in);
  for (std::size_t i = 0; i < kMaxPendingEvents; ++i) {
    check(full.queue(ev("e" + std::to_string(i), PendingKind::report, "g", i)) == OfflineError::none,
          "queue under cap refused");
  }
  check(full.queue(ev("over", PendingKind::report, "g", 5000)) == OfflineError::queue_full, "queue exceeded 1,000");
  check(full.pending_count() == kMaxPendingEvents, "overflow changed the queue");

  check(std::string(offline_error_name(OfflineError::pokoins_offline)) == "pokoins_offline", "error name wrong");

  std::cout << "CLI-07 offline mode: zero Pokoins offline, pending sync correct\n";
}
