#include "poko/ops/capacity_page.hpp"

#include <cstdint>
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

using poko::matchmaker::SlotRegistry;
using poko::matchmaker::WakeLock;
using poko::ops::CapacityHealth;
using poko::ops::CapacityPage;
using poko::ops::CapacitySnapshot;
using poko::ops::WakeStats;

SlotRegistry::Slot slot(std::string id, std::string game, SlotRegistry::Source source,
                        SlotRegistry::State state = SlotRegistry::State::ready) {
  SlotRegistry::Slot s;
  s.slot_id = std::move(id);
  s.game_id = std::move(game);
  s.source = source;
  s.state = state;
  s.region = "eu-west";
  return s;
}

void must_register(SlotRegistry& registry, const SlotRegistry::Slot& s, std::uint64_t now) {
  check(registry.register_slot(s, now) == SlotRegistry::Register::registered,
        "fixture slot refused");
}

void admit_n(SlotRegistry& registry, const std::string& id, std::uint32_t n, std::uint64_t now) {
  for (std::uint32_t i = 0; i < n; ++i) {
    check(registry.admit(id, now) == SlotRegistry::Admit::admitted, "fixture admit refused");
  }
}
}  // namespace

int main() {
  static_assert(!poko::ops::kCapacityPageMutatesState, "the page must stay read-only");
  static_assert(poko::ops::kSpaceInactivitySeconds == 172'800, "48 h inactivity window");
  static_assert(poko::ops::kWakeBootBudgetSeconds == 60, "60 s boot budget");

  // --- Empty registry: nowhere to place a session is red, not green. ---
  {
    SlotRegistry registry;
    WakeLock wake(registry);
    const auto snap = CapacityPage::build(registry, {}, wake, 1'000, 1'000);
    check(snap.platform_ccu_used == 0 && snap.platform_ccu_cap == 20, "empty counters wrong");
    check(snap.platform_seats_free() == 20 && !snap.platform_full(), "empty headroom wrong");
    check(!snap.any_capacity(), "empty registry reported capacity");
    check(snap.health() == CapacityHealth::red, "empty registry is not red");
    const auto notes = snap.notes();
    check(notes.size() == 1 && notes[0] == "no_ready_slots", "empty notes wrong");
  }

  // --- Real registry: platform counter, source split, per-game usage. ---
  const std::uint64_t now = 1'000;
  SlotRegistry registry;
  WakeLock wake(registry);
  must_register(registry, slot("a1", "alpha", SlotRegistry::Source::platform), now);
  must_register(registry, slot("a2", "alpha", SlotRegistry::Source::platform), now);
  must_register(registry, slot("a3", "alpha", SlotRegistry::Source::platform), now);
  check(registry.register_slot(slot("a4", "alpha", SlotRegistry::Source::platform), now) ==
            SlotRegistry::Register::platform_slot_cap,
        "fourth platform slot accepted");
  must_register(registry, slot("b1", "beta", SlotRegistry::Source::platform), now);
  must_register(registry, slot("d1", "alpha", SlotRegistry::Source::donated), now);
  must_register(registry, slot("y1", "beta", SlotRegistry::Source::byo), now);
  must_register(registry, slot("c1", "beta", SlotRegistry::Source::platform,
                               SlotRegistry::State::cold), now);
  // "c1" is beta's second platform slot; it is Cold so it holds no seats.

  const std::vector<std::string> ids = {"a1", "a2", "a3", "b1", "d1", "y1", "c1", "ghost"};

  admit_n(registry, "a1", 10, now);
  admit_n(registry, "a2", 6, now);
  {
    const auto snap = CapacityPage::build(registry, ids, wake, now, now);
    check(snap.platform_ccu_used == 16 && snap.platform_seats_free() == 4,
          "platform counter does not mirror the registry");
    check(snap.platform.ready == 4 && snap.platform.cold == 1 && snap.platform.total() == 5,
          "platform state counts wrong");
    check(snap.platform.seats_used == 16, "platform seats_used wrong");
    check(snap.donated.ready == 1 && snap.byo.ready == 1, "community state counts wrong");
    check(snap.health() == CapacityHealth::amber, "16 of 20 is not amber");
    const auto notes = snap.notes();
    check(notes.size() == 1 && notes[0] == "platform_ccu_low_headroom", "headroom note missing");
  }

  admit_n(registry, "b1", 4, now);
  check(registry.admit("a3", now) == SlotRegistry::Admit::platform_ccu_full,
        "twenty-first platform admission accepted");
  admit_n(registry, "d1", 5, now);  // donated capacity is on top of the cap
  {
    const auto snap = CapacityPage::build(registry, ids, wake, now, now);
    check(snap.platform_ccu_used == 20 && snap.platform_full(), "platform not reported full");
    check(snap.platform_seats_free() == 0, "seats_free is not zero at the cap");
    check(snap.donated.seats_used == 5 && snap.byo.seats_used == 0,
          "community seats not split by source");
    check(snap.community_seats_used() == 5 && snap.total_seats_used() == 25,
          "community/total seats wrong");
    check(snap.any_capacity(), "donated capacity ignored when platform is full");
    check(snap.health() == CapacityHealth::amber, "full platform with donated room is not amber");
    const auto notes = snap.notes();
    check(notes.size() == 2 && notes[0] == "platform_ccu_full" &&
              notes[1] == "platform_ccu_low_headroom",
          "full-platform notes wrong");

    // Per-game usage: sorted, platform only, flags the 3-slot cap.
    check(snap.games.size() == 2, "per-game rows wrong");
    check(snap.games[0].game_id == "alpha" && snap.games[0].platform_slots == 3 &&
              snap.games[0].seats_used == 16 && snap.games[0].at_slot_cap(),
          "alpha usage wrong");
    check(snap.games[1].game_id == "beta" && snap.games[1].platform_slots == 2 &&
              snap.games[1].seats_used == 4 && !snap.games[1].at_slot_cap(),
          "beta usage wrong");
    check(!snap.redacted, "operator snapshot marked redacted");

    // Public projection: identifiers gone, aggregates intact.
    const auto pub = snap.redact();
    check(pub.redacted && pub.games.empty(), "redact kept game ids");
    check(pub.platform_ccu_used == 20 && pub.donated.seats_used == 5 &&
              pub.platform.total() == 5 && pub.health() == snap.health() &&
              pub.notes() == snap.notes(),
          "redact changed the aggregates");
    check(!snap.redacted && snap.games.size() == 2, "redact mutated the source snapshot");
  }

  // Releasing a platform seat shows up on the next build; the page itself
  // never freed it.
  check(registry.release("a1"), "release refused");
  {
    const auto snap = CapacityPage::build(registry, ids, wake, now, now);
    check(snap.platform_ccu_used == 19 && !snap.platform_full(), "release not reflected");
  }

  // --- Wake statistics over the real BAK-12 log. ---
  {
    SlotRegistry wake_registry;
    WakeLock lock(wake_registry);
    must_register(wake_registry, slot("w1", "g", SlotRegistry::Source::platform,
                                      SlotRegistry::State::cold), 0);
    must_register(wake_registry, slot("w2", "g", SlotRegistry::Source::platform,
                                      SlotRegistry::State::cold), 0);
    must_register(wake_registry, slot("w3", "g", SlotRegistry::Source::platform,
                                      SlotRegistry::State::cold), 0);

    check(lock.trigger("w1", 100).has_value(), "w1 trigger refused");
    check(lock.health("w1", 130), "w1 health refused");  // 30 s, inside budget
    check(lock.trigger("w2", 200).has_value(), "w2 trigger refused");
    check(lock.health("w2", 270), "w2 health refused");  // 70 s, over budget
    check(lock.trigger("w3", 300).has_value(), "w3 trigger refused");
    lock.expire_locks(330);                              // first strike
    check(lock.trigger("w3", 400).has_value(), "w3 re-trigger refused");
    lock.expire_locks(430);                              // second strike: Dead

    const WakeStats stats = CapacityPage::summarize(lock.log());
    check(stats.attempts == 4, "attempts wrong");
    check(stats.ready == 2 && stats.timeouts == 1 && stats.failed_twice == 1,
          "outcome counts wrong");
    check(stats.median_seconds == 50, "even-count median wrong");  // (30+70)/2
    check(stats.slowest_seconds == 70 && stats.over_budget == 1, "slowest/over_budget wrong");
    check(!stats.median_over_budget(), "median 50 s flagged over the 60 s budget");

    const WakeStats empty = CapacityPage::summarize({});
    check(empty.attempts == 0 && empty.median_seconds == 0 && !empty.median_over_budget(),
          "empty wake log is not neutral");

    std::vector<WakeLock::WakeLog> three = lock.log();
    three.push_back({"w4", 500, 590, WakeLock::Outcome::ready});  // 90 s
    const WakeStats odd = CapacityPage::summarize(three);
    check(odd.ready == 3 && odd.median_seconds == 70 && odd.over_budget == 2,
          "odd-count median wrong");
    check(odd.median_over_budget(), "median 70 s not flagged over budget");

    CapacitySnapshot red;
    red.platform.ready = 1;
    red.platform_ccu_used = 1;
    red.seconds_until_shutdown = poko::ops::kSpaceInactivitySeconds;
    red.wakes = odd;
    check(red.health() == CapacityHealth::red, "median over budget is not red");
    const auto notes = red.notes();
    check(!notes.empty() && notes[0] == "median_wake_over_budget", "budget note missing");
  }

  // --- 48 h inactivity countdown. ---
  {
    const std::uint64_t last = 10'000;
    check(CapacityPage::keep_alive_deadline(last) == last + 172'800, "keep-alive deadline wrong");

    SlotRegistry r;
    WakeLock w(r);
    const std::uint64_t near = last + poko::ops::kSpaceInactivitySeconds - 3'600;
    must_register(r, slot("d", "g", SlotRegistry::Source::donated), near);
    const auto amber = CapacityPage::build(r, {"d"}, w, near, last);
    check(!amber.space_asleep && amber.seconds_until_shutdown == 3'600, "countdown wrong");
    check(amber.health() == CapacityHealth::amber, "one hour from shutdown is not amber");
    const auto amber_notes = amber.notes();
    check(amber_notes.size() == 1 && amber_notes[0] == "inactivity_shutdown_near",
          "shutdown-near note missing");

    SlotRegistry r2;
    WakeLock w2(r2);
    const std::uint64_t gone = last + poko::ops::kSpaceInactivitySeconds;
    must_register(r2, slot("d", "g", SlotRegistry::Source::donated), gone);
    const auto red = CapacityPage::build(r2, {"d"}, w2, gone, last);
    check(red.space_asleep && red.seconds_until_shutdown == 0, "asleep state wrong");
    check(!red.any_capacity(), "asleep Space reported capacity");
    check(red.health() == CapacityHealth::red, "asleep Space is not red");
    const auto red_notes = red.notes();
    check(!red_notes.empty() && red_notes[0] == "space_asleep", "asleep note missing");
  }

  // --- Green band and names. ---
  {
    CapacitySnapshot green;
    green.platform.ready = 2;
    green.platform_ccu_used = 5;
    green.seconds_until_shutdown = poko::ops::kSpaceInactivitySeconds;
    check(green.health() == CapacityHealth::green && green.notes().empty(), "green band wrong");
    check(poko::ops::name(CapacityHealth::amber) == "amber", "band names wrong");
  }

  std::cout << "OPS-08 HF capacity page passed\n";
}
