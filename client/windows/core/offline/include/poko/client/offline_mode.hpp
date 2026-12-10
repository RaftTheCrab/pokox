// CLI-07: offline mode and pending sync (spec 14 "Offline mode" and
// "Authentication").
//
//   Single-player only on the same engine and Mute VM. No grants, payouts or
//   spending. Market read-only with stale prices. Inventory last known,
//   read-only. Saves written locally with a pending-sync marker. Reports
//   queued locally. On reconnect, events submit with original timestamps and
//   idem keys; anything invalid at the time is rejected. Server state always
//   wins conflicts.
//
//   Offline with an expired token allows launching already-downloaded games
//   only; no token at all gives local guest mode, single-player cached games,
//   no Pokoins and no account saves.
//
// Limit: 1,000 pending events. The acceptance property "Zero Pokoins
// offline" is structural: there is no pending-event kind that moves Pokoins,
// and every Pokoin request is refused unless the session is online.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client {

inline constexpr std::size_t kMaxPendingEvents = 1'000;

enum class Connectivity : std::uint8_t {
  online,
  offline_signed_in,  // token present (possibly expired), no network
  guest,              // no token at all
};

// Kinds that may wait for sync. None of them moves Pokoins by design.
enum class PendingKind : std::uint8_t {
  save,
  report,
  achievement_progress,
};

enum class OfflineError : std::uint8_t {
  none,
  pokoins_offline,      // grant, payout or spend attempted while not online
  market_read_only,
  multiplayer_offline,
  game_not_downloaded,
  guest_no_account_saves,
  queue_full,
  duplicate_idem_key,
  empty_idem_key,
  not_online,
};

[[nodiscard]] inline const char* offline_error_name(OfflineError error) {
  switch (error) {
    case OfflineError::none: return "none";
    case OfflineError::pokoins_offline: return "pokoins_offline";
    case OfflineError::market_read_only: return "market_read_only";
    case OfflineError::multiplayer_offline: return "multiplayer_offline";
    case OfflineError::game_not_downloaded: return "game_not_downloaded";
    case OfflineError::guest_no_account_saves: return "guest_no_account_saves";
    case OfflineError::queue_full: return "queue_full";
    case OfflineError::duplicate_idem_key: return "duplicate_idem_key";
    case OfflineError::empty_idem_key: return "empty_idem_key";
    case OfflineError::not_online: return "not_online";
  }
  return "unknown";
}

struct PendingEvent {
  std::string idem_key;
  PendingKind kind = PendingKind::save;
  std::string game_id;
  std::uint64_t created_at = 0;  // original timestamp, never rewritten
  std::string payload;
};

enum class ServerVerdict : std::uint8_t {
  accepted,
  rejected,         // invalid at the time it happened: dropped
  server_wins,      // conflict: the server copy replaces the local one
};

struct SyncReport {
  std::size_t accepted = 0;
  std::size_t rejected = 0;
  std::size_t server_wins = 0;
  std::vector<std::string> overwritten_games;  // local saves replaced by server copies
};

class OfflineSession {
 public:
  explicit OfflineSession(Connectivity mode) : mode_(mode) {}

  [[nodiscard]] Connectivity mode() const { return mode_; }
  void set_mode(Connectivity mode) { mode_ = mode; }
  [[nodiscard]] bool online() const { return mode_ == Connectivity::online; }

  // Every Pokoin-moving request (grant, payout, spend, market order) goes
  // through here. Offline and guest sessions always refuse.
  [[nodiscard]] OfflineError request_pokoins(std::int64_t /*amount*/) const {
    return online() ? OfflineError::none : OfflineError::pokoins_offline;
  }

  [[nodiscard]] OfflineError place_market_order() const {
    return online() ? OfflineError::none : OfflineError::market_read_only;
  }

  // Launch policy. Offline sessions run single-player only and only games
  // already downloaded.
  [[nodiscard]] OfflineError can_launch(bool multiplayer, bool downloaded) const {
    if (online()) return OfflineError::none;
    if (multiplayer) return OfflineError::multiplayer_offline;
    if (!downloaded) return OfflineError::game_not_downloaded;
    return OfflineError::none;
  }

  // Queues an event for later sync. Online sessions submit directly instead.
  OfflineError queue(const PendingEvent& event) {
    if (event.idem_key.empty()) return OfflineError::empty_idem_key;
    if (mode_ == Connectivity::guest && event.kind == PendingKind::save) {
      return OfflineError::guest_no_account_saves;
    }
    if (keys_.count(event.idem_key)) return OfflineError::duplicate_idem_key;
    if (pending_.size() >= kMaxPendingEvents) return OfflineError::queue_full;
    keys_.insert(event.idem_key);
    pending_.push_back(event);
    return OfflineError::none;
  }

  // Games with a local save awaiting sync (the pending-sync marker).
  [[nodiscard]] std::set<std::string> pending_save_games() const {
    std::set<std::string> out;
    for (const auto& e : pending_) {
      if (e.kind == PendingKind::save) out.insert(e.game_id);
    }
    return out;
  }

  // The batch to submit on reconnect, oldest first with original timestamps.
  [[nodiscard]] std::vector<PendingEvent> outbound() const {
    return std::vector<PendingEvent>(pending_.begin(), pending_.end());
  }

  // Applies the server's verdict for each submitted event, in order. Every
  // submitted event leaves the queue whatever the verdict: the server has
  // ruled on it. Refused unless online.
  OfflineError apply_sync(const std::vector<ServerVerdict>& verdicts, SyncReport& report) {
    report = SyncReport{};
    if (!online()) return OfflineError::not_online;
    const std::size_t n = verdicts.size() < pending_.size() ? verdicts.size() : pending_.size();
    for (std::size_t i = 0; i < n; ++i) {
      const PendingEvent& e = pending_.front();
      switch (verdicts[i]) {
        case ServerVerdict::accepted: ++report.accepted; break;
        case ServerVerdict::rejected: ++report.rejected; break;
        case ServerVerdict::server_wins:
          ++report.server_wins;
          if (e.kind == PendingKind::save) report.overwritten_games.push_back(e.game_id);
          break;
      }
      keys_.erase(e.idem_key);
      pending_.pop_front();
    }
    return OfflineError::none;
  }

  [[nodiscard]] std::size_t pending_count() const { return pending_.size(); }

 private:
  Connectivity mode_;
  std::deque<PendingEvent> pending_;
  std::set<std::string> keys_;
};

}  // namespace poko::client
