// OPS-08: HF capacity page (queue row "ENH HF capacity page").
//
// "HF" is the single grandfathered Hugging Face CPU Basic Space that runs the
// platform backend/authority (docs/plan/03-architecture.md: 2 vCPU, 16 GB RAM,
// 50 GB non-persistent disk, 48 h inactivity shutdown mitigated by a Workers
// Cron Trigger every 10-15 min plus the Valkey wake lock). The architecture
// budgets 20 platform CCU, 100k Workers requests/day, 5 GB D1, 10 GB R2 and
// 1 GB Postgres at $0.
//
// This header is the read-only projection an ops page renders. It takes a
// snapshot of the BAK-11 slot registry (via the slots it is handed), the
// BAK-12 wake log, the last-activity tick and a set of quota meter readings,
// and derives one CapacityPage. It never admits, releases or wakes: the page
// has no reference to a registry and no mutating call exists.
//
// Threshold policy (invented here, not in the plan; tune before closing):
//   green  < 70 % of a budget, amber 70-89 %, red >= 90 %.
//   CCU page colour uses the same bands over the 20-seat cap.
//   The inactivity countdown goes amber under 6 h and red under 1 h.
#pragma once

#include "poko/matchmaker/slot_registry.hpp"
#include "poko/matchmaker/wake_lock.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::ops {

// Architecture constants the page reports against (docs/plan/03).
inline constexpr std::uint64_t kHfInactivityShutdownTicks = 48ULL * 60 * 60; // 48 h, seconds
inline constexpr std::uint64_t kHfCronPingMaxTicks = 15ULL * 60;            // cron every 10-15 min
inline constexpr std::uint32_t kHfVcpu = 2;
inline constexpr std::uint32_t kHfRamGb = 16;
inline constexpr std::uint32_t kHfDiskGb = 50;
inline constexpr std::uint64_t kWorkersRequestsPerDay = 100'000;
inline constexpr std::uint64_t kD1BudgetBytes = 5ULL * 1024 * 1024 * 1024;
inline constexpr std::uint64_t kR2BudgetBytes = 10ULL * 1024 * 1024 * 1024;
inline constexpr std::uint64_t kPostgresBudgetBytes = 1ULL * 1024 * 1024 * 1024;

// Band thresholds (percent of budget). Page-local policy, see header note.
inline constexpr std::uint32_t kAmberPercent = 70;
inline constexpr std::uint32_t kRedPercent = 90;
inline constexpr std::uint64_t kInactivityAmberTicks = 6ULL * 60 * 60;
inline constexpr std::uint64_t kInactivityRedTicks = 1ULL * 60 * 60;

enum class Band : std::uint8_t { green, amber, red };

inline std::string_view name(Band b) {
  switch (b) {
    case Band::green: return "green";
    case Band::amber: return "amber";
    case Band::red: return "red";
  }
  return "unknown";
}

// Percent of a budget, saturating at 100 and never dividing by zero.
inline std::uint32_t percent_of(std::uint64_t used, std::uint64_t budget) {
  if (budget == 0) return used == 0 ? 0U : 100U;
  if (used >= budget) return 100U;
  return static_cast<std::uint32_t>((used * 100) / budget);
}

inline Band band_for_percent(std::uint32_t pct) {
  if (pct >= kRedPercent) return Band::red;
  if (pct >= kAmberPercent) return Band::amber;
  return Band::green;
}

// One quota meter row: "Workers requests today 41,200 / 100,000 (41 %)".
struct QuotaMeter {
  std::string label;
  std::uint64_t used = 0;
  std::uint64_t budget = 0;
  std::uint32_t percent = 0;
  Band band = Band::green;
};

inline QuotaMeter make_meter(std::string label, std::uint64_t used, std::uint64_t budget) {
  QuotaMeter m;
  m.label = std::move(label);
  m.used = used;
  m.budget = budget;
  m.percent = percent_of(used, budget);
  m.band = band_for_percent(m.percent);
  return m;
}

// Raw meter readings the Worker hands the page (it has no quota API itself).
struct QuotaReadings {
  std::uint64_t workers_requests_today = 0;
  std::uint64_t d1_bytes = 0;
  std::uint64_t r2_bytes = 0;
  std::uint64_t postgres_bytes = 0;
  std::uint64_t hf_disk_bytes = 0; // non-persistent disk on the Space
};

// One slot row on the page, copied out of the registry snapshot.
struct SlotRow {
  std::string slot_id;
  std::string game_id;
  std::string region;
  matchmaker::SlotRegistry::Source source = matchmaker::SlotRegistry::Source::platform;
  matchmaker::SlotRegistry::State state = matchmaker::SlotRegistry::State::ready;
  std::uint32_t players = 0;
  std::uint32_t seats = matchmaker::SlotRegistry::kMaxPlayersPerSlot;
  // Ticks since the slot's last heartbeat at page time; 0 for Cold/Dead
  // slots whose heartbeat is not meaningful.
  std::uint64_t heartbeat_age_ticks = 0;
  bool heartbeat_overdue = false; // age >= 60 s TTL while the slot claims to be alive
};

// Summary of the BAK-12 D1 wake log.
struct WakeSummary {
  std::uint32_t total = 0;
  std::uint32_t ready = 0;
  std::uint32_t timeout = 0;
  std::uint32_t failed_twice = 0;
  std::uint64_t median_duration_ticks = 0; // of successful wakes; 0 when none
  bool median_over_watch = false;           // spec: "if median wake exceeds 20 s"
  std::uint32_t slots_dead_via_wake = 0;
};

struct CapacityPage {
  // Platform CCU of the hard cap (BAK-11).
  std::uint32_t platform_ccu = 0;
  std::uint32_t platform_ccu_cap = matchmaker::SlotRegistry::kPlatformCcuCap;
  std::uint32_t platform_ccu_percent = 0;
  Band platform_ccu_band = Band::green;
  bool platform_full = false; // allocation returns only donated/BYO or a queue

  // Seats that are not platform seats (donated + BYO), uncapped globally.
  std::uint32_t donated_players = 0;
  std::uint32_t byo_players = 0;

  // Slot state counts across every source.
  std::uint32_t slots_cold = 0;
  std::uint32_t slots_waking = 0;
  std::uint32_t slots_ready = 0;
  std::uint32_t slots_full = 0;
  std::uint32_t slots_draining = 0;
  std::uint32_t slots_dead = 0;
  std::vector<SlotRow> slots; // sorted by slot_id for a stable page

  WakeSummary wakes;

  // 48 h inactivity countdown for the Space itself.
  std::uint64_t idle_ticks = 0;
  std::uint64_t ticks_until_shutdown = 0;
  Band inactivity_band = Band::green;
  bool cron_ping_overdue = false; // idle longer than the cron's own 15 min interval

  std::vector<QuotaMeter> meters;

  // Worst band on the page; the one colour an ops header shows.
  Band overall = Band::green;
};

namespace detail {

inline Band worse(Band a, Band b) { return static_cast<std::uint8_t>(a) >= static_cast<std::uint8_t>(b) ? a : b; }

inline std::uint64_t median_of_sorted(std::vector<std::uint64_t>& v) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end());
  const std::size_t n = v.size();
  if (n % 2 == 1) return v[n / 2];
  return (v[n / 2 - 1] + v[n / 2]) / 2;
}

}  // namespace detail

// Build the page from a registry snapshot (the caller copies the slots it
// wants shown; the Worker reads them from D1), the wake log, the last tick
// at which the Space saw any request, and quota readings. `now_tick` is
// server time in seconds. The function is pure: nothing is touched.
inline CapacityPage build_capacity_page(const std::vector<matchmaker::SlotRegistry::Slot>& slots,
                                        const std::vector<matchmaker::WakeLock::WakeLog>& wake_log,
                                        const std::vector<std::string>& dead_via_wake,
                                        std::uint64_t last_activity_tick,
                                        std::uint64_t now_tick,
                                        const QuotaReadings& readings) {
  using Reg = matchmaker::SlotRegistry;
  using WL = matchmaker::WakeLock;
  CapacityPage page;

  // Slots and the derived CCU. The platform counter is recomputed from the
  // snapshot rather than trusted from a report, same rule as the registry.
  for (const Reg::Slot& s : slots) {
    SlotRow row;
    row.slot_id = s.slot_id;
    row.game_id = s.game_id;
    row.region = s.region;
    row.source = s.source;
    row.state = s.state;
    row.players = s.players;
    const bool alive = s.state == Reg::State::ready || s.state == Reg::State::full ||
                       s.state == Reg::State::draining || s.state == Reg::State::waking;
    if (alive) {
      row.heartbeat_age_ticks = now_tick >= s.last_heartbeat_tick ? now_tick - s.last_heartbeat_tick : 0;
      row.heartbeat_overdue = row.heartbeat_age_ticks >= Reg::kHeartbeatTtlTicks;
    }
    switch (s.state) {
      case Reg::State::cold: ++page.slots_cold; break;
      case Reg::State::waking: ++page.slots_waking; break;
      case Reg::State::ready: ++page.slots_ready; break;
      case Reg::State::full: ++page.slots_full; break;
      case Reg::State::draining: ++page.slots_draining; break;
      case Reg::State::dead: ++page.slots_dead; break;
    }
    if (s.state != Reg::State::dead) {
      switch (s.source) {
        case Reg::Source::platform: page.platform_ccu += s.players; break;
        case Reg::Source::donated: page.donated_players += s.players; break;
        case Reg::Source::byo: page.byo_players += s.players; break;
      }
    }
    page.slots.push_back(std::move(row));
  }
  std::sort(page.slots.begin(), page.slots.end(),
            [](const SlotRow& a, const SlotRow& b) { return a.slot_id < b.slot_id; });

  // The page can only ever show at most the cap: the registry makes more
  // structurally impossible, and a snapshot that disagrees is clamped so the
  // header stays truthful while the discrepancy shows in the rows.
  page.platform_ccu = std::min(page.platform_ccu, page.platform_ccu_cap);
  page.platform_ccu_percent = percent_of(page.platform_ccu, page.platform_ccu_cap);
  page.platform_ccu_band = band_for_percent(page.platform_ccu_percent);
  page.platform_full = page.platform_ccu >= page.platform_ccu_cap;

  // Wake log summary.
  std::vector<std::uint64_t> durations;
  for (const WL::WakeLog& w : wake_log) {
    ++page.wakes.total;
    switch (w.outcome) {
      case WL::Outcome::ready:
        ++page.wakes.ready;
        durations.push_back(w.ended_tick >= w.started_tick ? w.ended_tick - w.started_tick : 0);
        break;
      case WL::Outcome::timeout: ++page.wakes.timeout; break;
      case WL::Outcome::failed_twice: ++page.wakes.failed_twice; break;
    }
  }
  page.wakes.median_duration_ticks = detail::median_of_sorted(durations);
  page.wakes.median_over_watch = !durations.empty() && page.wakes.median_duration_ticks > WL::kMedianWatchTicks;
  page.wakes.slots_dead_via_wake = static_cast<std::uint32_t>(dead_via_wake.size());

  // Inactivity countdown.
  page.idle_ticks = now_tick >= last_activity_tick ? now_tick - last_activity_tick : 0;
  page.ticks_until_shutdown = page.idle_ticks >= kHfInactivityShutdownTicks ? 0 : kHfInactivityShutdownTicks - page.idle_ticks;
  if (page.ticks_until_shutdown <= kInactivityRedTicks) page.inactivity_band = Band::red;
  else if (page.ticks_until_shutdown <= kInactivityAmberTicks) page.inactivity_band = Band::amber;
  else page.inactivity_band = Band::green;
  page.cron_ping_overdue = page.idle_ticks > kHfCronPingMaxTicks;

  // Quota meters, fixed order so the page layout is stable.
  page.meters.push_back(make_meter("Workers requests today", readings.workers_requests_today, kWorkersRequestsPerDay));
  page.meters.push_back(make_meter("D1 storage", readings.d1_bytes, kD1BudgetBytes));
  page.meters.push_back(make_meter("R2 storage", readings.r2_bytes, kR2BudgetBytes));
  page.meters.push_back(make_meter("Postgres storage", readings.postgres_bytes, kPostgresBudgetBytes));
  page.meters.push_back(make_meter("HF Space disk", readings.hf_disk_bytes, static_cast<std::uint64_t>(kHfDiskGb) * 1024 * 1024 * 1024));

  // Overall colour: worst of CCU, inactivity, any meter, and a red for any
  // slot whose heartbeat is overdue while it still claims to be alive.
  page.overall = detail::worse(page.platform_ccu_band, page.inactivity_band);
  for (const QuotaMeter& m : page.meters) page.overall = detail::worse(page.overall, m.band);
  for (const SlotRow& r : page.slots) {
    if (r.heartbeat_overdue) page.overall = Band::red;
  }
  if (page.wakes.median_over_watch) page.overall = detail::worse(page.overall, Band::amber);
  return page;
}

// Plain-text rendering for the ops page / Poko Bot `!capacity` reply.
// Deterministic for a given page; no locale, no floats.
inline std::string render_capacity_text(const CapacityPage& page) {
  std::string out;
  out += "HF capacity: ";
  out += name(page.overall);
  out += "\nPlatform CCU " + std::to_string(page.platform_ccu) + "/" + std::to_string(page.platform_ccu_cap) +
         " (" + std::to_string(page.platform_ccu_percent) + "%, " + std::string(name(page.platform_ccu_band)) + ")";
  if (page.platform_full) out += " FULL: allocation serves donated/BYO or queue";
  out += "\nDonated players " + std::to_string(page.donated_players) + ", BYO players " + std::to_string(page.byo_players);
  out += "\nSlots cold " + std::to_string(page.slots_cold) + " waking " + std::to_string(page.slots_waking) +
         " ready " + std::to_string(page.slots_ready) + " full " + std::to_string(page.slots_full) +
         " draining " + std::to_string(page.slots_draining) + " dead " + std::to_string(page.slots_dead);
  out += "\nWakes " + std::to_string(page.wakes.total) + " (ready " + std::to_string(page.wakes.ready) +
         ", timeout " + std::to_string(page.wakes.timeout) + ", failed twice " + std::to_string(page.wakes.failed_twice) +
         "), median " + std::to_string(page.wakes.median_duration_ticks) + "s";
  if (page.wakes.median_over_watch) out += " OVER 20s WATCH";
  out += "\nSpace idle " + std::to_string(page.idle_ticks) + "s, shutdown in " +
         std::to_string(page.ticks_until_shutdown) + "s (" + std::string(name(page.inactivity_band)) + ")";
  if (page.cron_ping_overdue) out += " CRON PING OVERDUE";
  for (const QuotaMeter& m : page.meters) {
    out += "\n" + m.label + " " + std::to_string(m.used) + "/" + std::to_string(m.budget) + " (" +
           std::to_string(m.percent) + "%, " + std::string(name(m.band)) + ")";
  }
  for (const SlotRow& r : page.slots) {
    if (r.heartbeat_overdue) out += "\nSLOT " + r.slot_id + " heartbeat overdue by " + std::to_string(r.heartbeat_age_ticks) + "s";
  }
  out += '\n';
  return out;
}

}  // namespace poko::ops
