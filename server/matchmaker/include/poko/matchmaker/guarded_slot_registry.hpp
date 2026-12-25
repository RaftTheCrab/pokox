// G11: the platform CCU counter cannot race past 20.
//
// SlotRegistry (BAK-11) proves the cap deterministically for one caller at a
// time. In production the D1 row is updated in one transaction; this facade is
// the in-process equivalent: every mutation runs under one mutex, so the
// check-and-increment inside admit() is observed atomically by every thread.
// Readers get the same lock, so a snapshot is never torn.
#pragma once

#include "poko/matchmaker/slot_registry.hpp"

#include <cstdint>
#include <mutex>
#include <string>

namespace poko::matchmaker {

class GuardedSlotRegistry {
 public:
  using Admit = SlotRegistry::Admit;
  using Register = SlotRegistry::Register;
  using Slot = SlotRegistry::Slot;

  [[nodiscard]] Register register_slot(const Slot& slot, std::uint64_t now_tick) {
    const std::scoped_lock lock(mutex_);
    return registry_.register_slot(slot, now_tick);
  }

  [[nodiscard]] Admit admit(const std::string& slot_id, std::uint64_t now_tick) {
    const std::scoped_lock lock(mutex_);
    return registry_.admit(slot_id, now_tick);
  }

  [[nodiscard]] bool release(const std::string& slot_id) {
    const std::scoped_lock lock(mutex_);
    return registry_.release(slot_id);
  }

  [[nodiscard]] bool heartbeat(const std::string& slot_id, std::uint32_t reported,
                               std::uint64_t now_tick) {
    const std::scoped_lock lock(mutex_);
    return registry_.heartbeat(slot_id, reported, now_tick);
  }

  void expire(std::uint64_t now_tick) {
    const std::scoped_lock lock(mutex_);
    registry_.expire(now_tick);
  }

  [[nodiscard]] std::uint32_t platform_ccu(std::uint64_t now_tick) {
    const std::scoped_lock lock(mutex_);
    return registry_.platform_ccu(now_tick);
  }

  // Consistent snapshot of one slot's player count (0 if unknown).
  [[nodiscard]] std::uint32_t players(const std::string& slot_id) {
    const std::scoped_lock lock(mutex_);
    const Slot* slot = registry_.find(slot_id);
    return slot ? slot->players : 0U;
  }

  // Sum of players across every platform slot, taken under the same lock as
  // the global counter so the two can be compared without a torn read.
  struct Snapshot {
    std::uint32_t platform_ccu = 0;
    std::uint32_t platform_players = 0;
  };
  [[nodiscard]] Snapshot snapshot(std::uint64_t now_tick,
                                  const std::string* platform_slots,
                                  std::size_t count) {
    const std::scoped_lock lock(mutex_);
    Snapshot out;
    out.platform_ccu = registry_.platform_ccu(now_tick);
    for (std::size_t i = 0; i < count; ++i) {
      const Slot* slot = registry_.find(platform_slots[i]);
      if (slot && slot->source == SlotRegistry::Source::platform) {
        out.platform_players += slot->players;
      }
    }
    return out;
  }

 private:
  std::mutex mutex_;
  SlotRegistry registry_;
};

}  // namespace poko::matchmaker
