// OPS-08 acceptance: the HF capacity page reports platform CCU of the 20
// cap, slot states, wake outcomes, the 48 h inactivity countdown and quota
// meters, all derived from a registry snapshot without mutating anything.
#include "poko/ops/hf_capacity.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "OPS-08 failed: " << message << '\n';
    std::exit(1);
  }
}

using Reg = poko::matchmaker::SlotRegistry;
using WL = poko::matchmaker::WakeLock;

Reg::Slot mk(const std::string& id, Reg::Source src = Reg::Source::platform, const std::string& game = "g1") {
  Reg::Slot s;
  s.slot_id = id;
  s.game_id = game;
  s.source = src;
  return s;
}

std::vector<Reg::Slot> snapshot(Reg& reg, const std::vector<std::string>& ids) {
  std::vector<Reg::Slot> out;
  for (const auto& id : ids) {
    const Reg::Slot* s = reg.find(id);
    if (s) out.push_back(*s);
  }
  return out;
}
}  // namespace

int main() {
  using namespace poko::ops;

  // Band maths.
  check(percent_of(0, 100) == 0 && percent_of(50, 100) == 50 && percent_of(150, 100) == 100, "percent_of wrong");
  check(percent_of(0, 0) == 0 && percent_of(1, 0) == 100, "zero budget not handled");
  check(band_for_percent(69) == Band::green && band_for_percent(70) == Band::amber &&
            band_for_percent(89) == Band::amber && band_for_percent(90) == Band::red,
        "band thresholds wrong");
  check(name(Band::amber) == "amber", "band name wrong");

  // Empty page: nothing registered, fresh activity, zero quota use.
  {
    QuotaReadings q;
    const CapacityPage page = build_capacity_page({}, {}, {}, 1000, 1000, q);
    check(page.platform_ccu == 0 && page.platform_ccu_cap == 20 && !page.platform_full, "empty CCU wrong");
    check(page.slots.empty() && page.wakes.total == 0, "empty page has rows");
    check(page.idle_ticks == 0 && page.ticks_until_shutdown == kHfInactivityShutdownTicks, "idle wrong");
    check(page.meters.size() == 5 && page.meters[0].budget == kWorkersRequestsPerDay, "meter set wrong");
    check(page.overall == Band::green && !page.cron_ping_overdue, "empty page not green");
  }

  // Live registry: 3 platform slots, 20 admissions fill the cap; a donated
  // slot adds seats on top without touching platform CCU.
  Reg reg;
  check(reg.register_slot(mk("s1"), 0) == Reg::Register::registered, "s1");
  check(reg.register_slot(mk("s2"), 0) == Reg::Register::registered, "s2");
  check(reg.register_slot(mk("s3"), 0) == Reg::Register::registered, "s3");
  check(reg.register_slot(mk("d1", Reg::Source::donated), 0) == Reg::Register::registered, "d1");
  check(reg.register_slot(mk("b1", Reg::Source::byo, "g2"), 0) == Reg::Register::registered, "b1");
  for (int i = 0; i < 25; ++i) {
    const char* slot = (i % 3 == 0) ? "s1" : (i % 3 == 1) ? "s2" : "s3";
    (void)reg.admit(slot, 0);
  }
  for (int i = 0; i < 7; ++i) (void)reg.admit("d1", 0);
  for (int i = 0; i < 3; ++i) (void)reg.admit("b1", 0);
  const std::vector<std::string> ids{"s1", "s2", "s3", "d1", "b1"};

  WL lock(reg);
  QuotaReadings q;
  q.workers_requests_today = 41'200;
  q.d1_bytes = 512ULL * 1024 * 1024;
  {
    const CapacityPage page = build_capacity_page(snapshot(reg, ids), lock.log(), lock.dead_via_wake(), 10, 10, q);
    check(page.platform_ccu == 20 && page.platform_ccu_percent == 100 && page.platform_ccu_band == Band::red,
          "full platform CCU not reported");
    check(page.platform_full, "platform_full not set at cap");
    check(page.platform_ccu == reg.platform_ccu(10), "page CCU disagrees with registry counter");
    check(page.donated_players == 7 && page.byo_players == 3, "non-platform seats wrong");
    check(page.slots.size() == 5 && page.slots[0].slot_id == "b1" && page.slots[4].slot_id == "s3",
          "rows not sorted by slot id");
    check(page.slots_ready == 5 && page.slots_full == 0, "state counts wrong (20 seats over 3 slots, none full)");
    check(page.meters[0].used == 41'200 && page.meters[0].percent == 41 && page.meters[0].band == Band::green,
          "workers meter wrong");
    check(page.meters[1].percent == 10, "d1 meter wrong");
    check(page.overall == Band::red, "overall should be red at full CCU");
    check(!page.slots[0].heartbeat_overdue && page.slots[0].heartbeat_age_ticks == 10, "heartbeat age wrong");
    // Building the page did not change the registry.
    check(reg.platform_ccu(10) == 20 && reg.find("d1")->players == 7, "page build mutated registry");
    const std::string text = render_capacity_text(page);
    check(text.find("Platform CCU 20/20 (100%, red) FULL") != std::string::npos, "text header wrong");
    check(text.find("Workers requests today 41200/100000 (41%, green)") != std::string::npos, "text meter wrong");
  }

  // Releases drop the band; 13 seats of 20 is 65 % green, 14 is 70 % amber.
  for (int i = 0; i < 7; ++i) (void)reg.release("s1");
  {
    const CapacityPage page = build_capacity_page(snapshot(reg, ids), lock.log(), lock.dead_via_wake(), 10, 10, q);
    check(page.platform_ccu == 13 && page.platform_ccu_band == Band::green && !page.platform_full, "65% not green");
  }
  (void)reg.admit("s1", 10);
  {
    const CapacityPage page = build_capacity_page(snapshot(reg, ids), lock.log(), lock.dead_via_wake(), 10, 10, q);
    check(page.platform_ccu == 14 && page.platform_ccu_band == Band::amber, "70% not amber");
  }

  // A slot whose heartbeat is overdue while it claims Ready turns the page
  // red and is named in the text. (Snapshot taken before expire() runs.)
  {
    std::vector<Reg::Slot> snap = snapshot(reg, ids);
    const CapacityPage page = build_capacity_page(snap, lock.log(), lock.dead_via_wake(), 70, 70, q);
    bool any_overdue = false;
    for (const SlotRow& r : page.slots) any_overdue = any_overdue || r.heartbeat_overdue;
    check(any_overdue && page.overall == Band::red, "overdue heartbeat not flagged");
    check(render_capacity_text(page).find("heartbeat overdue") != std::string::npos, "overdue not rendered");
  }

  // Wake log: one ready wake of 12 s, one timeout, one failed-twice that
  // killed a slot; median is over successful wakes only.
  Reg wreg;
  Reg::Slot c1 = mk("c1"); c1.state = Reg::State::cold;
  Reg::Slot c2 = mk("c2"); c2.state = Reg::State::cold;
  check(wreg.register_slot(c1, 0) == Reg::Register::registered, "c1");
  check(wreg.register_slot(c2, 0) == Reg::Register::registered, "c2");
  WL wlock(wreg);
  check(wlock.trigger("c1", 0).has_value(), "c1 wake");
  check(wlock.health("c1", 12), "c1 health");
  check(wlock.trigger("c2", 100).has_value(), "c2 wake 1");
  wlock.expire_locks(130);                            // timeout #1, back to Cold
  check(wlock.trigger("c2", 200).has_value(), "c2 wake 2");
  wlock.expire_locks(230);                            // timeout #2 => failed_twice, Dead
  {
    const CapacityPage page = build_capacity_page(snapshot(wreg, {"c1", "c2"}), wlock.log(), wlock.dead_via_wake(), 230, 230, q);
    check(page.wakes.total == 3 && page.wakes.ready == 1 && page.wakes.timeout == 1 && page.wakes.failed_twice == 1,
          "wake outcome counts wrong");
    check(page.wakes.median_duration_ticks == 12 && !page.wakes.median_over_watch, "median wrong");
    check(page.wakes.slots_dead_via_wake == 1 && page.slots_dead == 1 && page.slots_ready == 1, "dead via wake wrong");
    // Dead slot carries no heartbeat age and is never flagged overdue.
    for (const SlotRow& r : page.slots) {
      if (r.slot_id == "c2") check(!r.heartbeat_overdue && r.heartbeat_age_ticks == 0, "dead slot flagged overdue");
    }
  }
  // Median over the 20 s watch raises amber.
  {
    std::vector<WL::WakeLog> slow{{"c1", 0, 25, WL::Outcome::ready}, {"c1", 100, 131, WL::Outcome::ready},
                                  {"c1", 200, 205, WL::Outcome::ready}};
    const CapacityPage page = build_capacity_page({}, slow, {}, 0, 0, QuotaReadings{});
    check(page.wakes.median_duration_ticks == 25 && page.wakes.median_over_watch, "watch not raised");
    check(page.overall == Band::amber, "slow median not amber");
  }

  // Inactivity countdown: 48 h minus idle; amber under 6 h, red under 1 h,
  // zero (never negative) past the window; cron overdue past 15 min idle.
  {
    QuotaReadings z;
    CapacityPage p = build_capacity_page({}, {}, {}, 0, kHfCronPingMaxTicks, z);
    check(!p.cron_ping_overdue && p.inactivity_band == Band::green, "15 min idle should be fine");
    p = build_capacity_page({}, {}, {}, 0, kHfCronPingMaxTicks + 1, z);
    check(p.cron_ping_overdue, "cron overdue not flagged");
    p = build_capacity_page({}, {}, {}, 0, kHfInactivityShutdownTicks - kInactivityAmberTicks, z);
    check(p.inactivity_band == Band::amber && p.ticks_until_shutdown == kInactivityAmberTicks, "6 h not amber");
    p = build_capacity_page({}, {}, {}, 0, kHfInactivityShutdownTicks - kInactivityRedTicks, z);
    check(p.inactivity_band == Band::red && p.overall == Band::red, "1 h not red");
    p = build_capacity_page({}, {}, {}, 0, kHfInactivityShutdownTicks + 500, z);
    check(p.ticks_until_shutdown == 0 && p.idle_ticks == kHfInactivityShutdownTicks + 500, "past window not clamped");
    p = build_capacity_page({}, {}, {}, 500, 100, z); // clock went backwards
    check(p.idle_ticks == 0, "negative idle not clamped");
  }

  // Quota meters: 70 % amber, 90 % red, over budget saturates at 100 %.
  {
    QuotaReadings r;
    r.workers_requests_today = 70'000;
    r.r2_bytes = kR2BudgetBytes / 10 * 9;
    r.postgres_bytes = kPostgresBudgetBytes * 2;
    const CapacityPage p = build_capacity_page({}, {}, {}, 0, 0, r);
    check(p.meters[0].band == Band::amber, "70% workers not amber");
    check(p.meters[2].percent == 90 && p.meters[2].band == Band::red, "90% r2 not red");
    check(p.meters[3].percent == 100 && p.meters[3].band == Band::red, "over budget not saturated");
    check(p.overall == Band::red, "meter red not propagated");
  }

  // A snapshot claiming more platform seats than the cap (only possible if
  // the source is not the registry) is clamped in the header, not inflated.
  {
    std::vector<Reg::Slot> forged;
    for (int i = 0; i < 3; ++i) {
      Reg::Slot s = mk("f" + std::to_string(i));
      s.players = 20;
      forged.push_back(s);
    }
    const CapacityPage p = build_capacity_page(forged, {}, {}, 0, 0, QuotaReadings{});
    check(p.platform_ccu == 20 && p.platform_ccu_percent == 100 && p.platform_full, "forged snapshot not clamped");
  }

  std::cout << "OPS-08 HF capacity page passed\n";
}
