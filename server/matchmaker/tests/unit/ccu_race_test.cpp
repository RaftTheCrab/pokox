// G11 acceptance: "Platform CCU counter cannot race past 20".
//
// 64 threads interleave admits and releases across three platform slots and
// one donated slot. Every observation of the global counter must be <= 20,
// the final counter must equal the sum of live platform seats, and the
// donated slot must never contribute to the platform number.
#include "poko/matchmaker/guarded_slot_registry.hpp"

#include <atomic>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

int errors = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    ++errors;
    std::cerr << "FAIL: " << what << '\n';
  }
}

using namespace poko::matchmaker;
using Reg = GuardedSlotRegistry;

Reg::Slot mk(const std::string& id, SlotRegistry::Source src, const std::string& game) {
  Reg::Slot s;
  s.slot_id = id;
  s.game_id = game;
  s.source = src;
  return s;
}

}  // namespace

int main() {
  constexpr unsigned kThreads = 64;
  constexpr unsigned kOpsPerThread = 2'000;
  const std::string platform_slots[] = {"p1", "p2", "p3"};
  const std::string donated = "d1";

  Reg reg;
  for (const std::string& id : platform_slots) {
    check(reg.register_slot(mk(id, SlotRegistry::Source::platform, "g1"), 0) ==
              SlotRegistry::Register::registered,
          "platform slot registered");
  }
  check(reg.register_slot(mk(donated, SlotRegistry::Source::donated, "g1"), 0) ==
            SlotRegistry::Register::registered,
        "donated slot registered");

  std::atomic<std::uint32_t> max_seen{0};
  std::atomic<std::uint32_t> admitted{0};
  std::atomic<std::uint32_t> refused_ccu{0};
  std::atomic<bool> go{false};

  auto worker = [&](unsigned thread_index) {
    while (!go.load(std::memory_order_acquire)) {
    }
    std::uint32_t local_state = 0x9E3779B9u ^ (thread_index * 0x85EBCA6Bu);
    for (unsigned op = 0; op < kOpsPerThread; ++op) {
      // xorshift32: deterministic per thread, no shared RNG state.
      local_state ^= local_state << 13;
      local_state ^= local_state >> 17;
      local_state ^= local_state << 5;
      const bool use_donated = (local_state & 0x7u) == 0u;
      const std::string& slot = use_donated ? donated : platform_slots[local_state % 3u];
      const bool do_release = (local_state & 0x3u) == 0u;

      if (do_release) {
        (void)reg.release(slot);
      } else {
        const auto result = reg.admit(slot, 0);
        if (result == SlotRegistry::Admit::admitted) admitted.fetch_add(1, std::memory_order_relaxed);
        if (result == SlotRegistry::Admit::platform_ccu_full) refused_ccu.fetch_add(1, std::memory_order_relaxed);
      }

      const std::uint32_t ccu = reg.platform_ccu(0);
      std::uint32_t prev = max_seen.load(std::memory_order_relaxed);
      while (ccu > prev && !max_seen.compare_exchange_weak(prev, ccu, std::memory_order_relaxed)) {
      }
    }
  };

  std::vector<std::thread> threads;
  threads.reserve(kThreads);
  for (unsigned t = 0; t < kThreads; ++t) threads.emplace_back(worker, t);
  go.store(true, std::memory_order_release);
  for (std::thread& t : threads) t.join();

  check(max_seen.load() <= SlotRegistry::kPlatformCcuCap,
        "platform CCU was observed above 20 during the race");
  check(refused_ccu.load() > 0, "the race never reached the cap; test is not exercising it");
  check(admitted.load() > SlotRegistry::kPlatformCcuCap,
        "releases should have allowed more than 20 total admissions over the run");

  const Reg::Snapshot snap = reg.snapshot(0, platform_slots, 3);
  check(snap.platform_ccu <= SlotRegistry::kPlatformCcuCap, "final CCU is within the cap");
  check(snap.platform_ccu == snap.platform_players,
        "global counter equals the sum of live platform seats (no leak, no underflow)");
  check(reg.players(donated) <= SlotRegistry::kMaxPlayersPerSlot,
        "donated slot never exceeded its per-slot cap");

  // Drain the platform slots to zero and prove the counter follows exactly.
  for (const std::string& id : platform_slots) {
    while (reg.release(id)) {
    }
  }
  check(reg.platform_ccu(0) == 0, "releasing every platform seat returns the counter to zero");

  if (errors == 0) {
    std::cout << "G11 CCU race gate passed (max observed " << max_seen.load()
              << ", admitted " << admitted.load() << ", refused at cap "
              << refused_ccu.load() << ")\n";
  }
  return errors == 0 ? 0 : 1;
}
