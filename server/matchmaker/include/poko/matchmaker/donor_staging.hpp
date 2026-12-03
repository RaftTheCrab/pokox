// COM-04: donor staging 72 h (spec 18 "Donated servers"; queue row COM-04
// acceptance "Staging before production").
//
// Spec 18: "Hosts follow: donor agreement -> scoped token -> challenge ->
// 72 h staging -> production pool." Rollout: "Trusted contributors only for
// first 30 days, then staged 72 h." Withdrawal: "24 h notice, graceful
// drain, no penalty."
//
// This module sits on top of BAK-13's verified BYO registration: a donor
// node that passes the signature, nonce and endpoint-challenge gate enters
// the staging pool, not production. Production placement is refused until
// the node has spent 72 h in staging with a live slot (the registry's 60 s
// heartbeat TTL still binds) — so "staged 72 h" is a property of elapsed
// time over a running node, never a flag a caller can set. The first 30
// days of the donor programme admit trusted contributors only; the trust
// bit is passed in by the caller because it is COM-03's ladder rung, and
// matchmaker does not depend on identity. Withdrawal takes a 24 h notice:
// no new production placements from the notice, existing sessions finish,
// then the registry drains the slot — reputation and badges are untouched,
// and re-enrolling later starts a fresh staging window.
#pragma once

#include "poko/matchmaker/byo_registration.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace poko::matchmaker {

class DonorStaging {
public:
  // 1 tick = 1 s, matching SlotRegistry's 60-tick heartbeat TTL.
  static constexpr std::uint64_t kStagingTicks = 72ull * 60 * 60;             // 72 h staging
  static constexpr std::uint64_t kWithdrawNoticeTicks = 24ull * 60 * 60;      // 24 h notice
  static constexpr std::uint64_t kTrustedRolloutTicks = 30ull * 24 * 60 * 60; // first 30 days

  enum class Phase : std::uint8_t { staging, production, withdrawing, withdrawn };
  enum class Pool : std::uint8_t { staging, production };

  struct Node {
    std::string node_id;
    std::string game_id;
    std::string slot_id;
    bool trusted = false;
    std::uint64_t staged_since = 0;
    std::uint64_t withdraw_since = 0;
    Phase phase = Phase::staging;
  };

  // `platform_start_tick` anchors the 30-day trusted-only rollout window.
  DonorStaging(ByoRegistration& byo, SlotRegistry& registry, std::uint64_t platform_start_tick = 0)
      : byo_(byo), registry_(registry), platform_start_(platform_start_tick) {}

  // Enroll a donor node. Fail-closed and in order: the rollout trust check
  // runs before the registration gate, so a refused enrollment writes
  // neither a node nor a slot; a registration refused by BAK-13 (bad
  // signature, replayed nonce, unchallenged endpoint) writes nothing
  // either.
  enum class Enroll : std::uint8_t {
    staged,
    trusted_only_rollout,
    duplicate_node,
    registration_refused,
  };
  [[nodiscard]] Enroll enroll(const std::string& node_id, bool trusted,
                              const ByoRegistration::Request& r, const std::string& developer_key_id,
                              std::uint64_t now_tick) {
    auto it = nodes_.find(node_id);
    if (it != nodes_.end() && it->second.phase != Phase::withdrawn) return Enroll::duplicate_node;
    if (now_tick < platform_start_ + kTrustedRolloutTicks && !trusted) return Enroll::trusted_only_rollout;
    if (byo_.register_slot(r, developer_key_id, now_tick) != ByoRegistration::Register::registered)
      return Enroll::registration_refused;

    Node n;
    n.node_id = node_id;
    n.game_id = r.game_id;
    n.slot_id = ByoRegistration::slot_id_for(r);
    n.trusted = trusted;
    n.staged_since = now_tick;
    n.phase = Phase::staging;
    nodes_[node_id] = n;
    return Enroll::staged;
  }

  // Time moves nodes on: a staging node whose 72 h window has elapsed and
  // whose slot is still alive is promoted to production; a withdrawing
  // node past its 24 h notice hands its slot to the registry drain.
  // Returns the number of phase changes.
  std::uint32_t advance(std::uint64_t now_tick) {
    registry_.expire(now_tick);
    std::uint32_t changed = 0;
    for (auto& [id, n] : nodes_) {
      (void)id;
      if (n.phase == Phase::staging && now_tick >= n.staged_since + kStagingTicks) {
        const auto* slot = registry_.find(n.slot_id);
        if (slot == nullptr || slot->state == SlotRegistry::State::dead) continue;
        n.phase = Phase::production;
        ++changed;
      } else if (n.phase == Phase::withdrawing && now_tick >= n.withdraw_since + kWithdrawNoticeTicks) {
        (void)registry_.begin_drain(n.slot_id, now_tick);
        n.phase = Phase::withdrawn;
        ++changed;
      }
    }
    return changed;
  }

  // Admission against a pool. The headline: production is refused while
  // the node is still staging — before the 72 h window, and equally for a
  // caller that skips advance(), because admission advances first. The
  // registry's own seat check runs last, so a live staging node really
  // consumes capacity and a full/dead slot still refuses.
  enum class Admit : std::uint8_t {
    admitted,
    unknown_node,
    staging_before_production,
    staging_closed, // staging traffic after promotion or withdrawal
    withdrawing,    // no new production placements during the notice
    withdrawn,
    registry_refused,
  };
  [[nodiscard]] Admit admit(const std::string& node_id, Pool pool, std::uint64_t now_tick) {
    advance(now_tick);
    auto it = nodes_.find(node_id);
    if (it == nodes_.end()) return Admit::unknown_node;
    const Node& n = it->second;
    if (pool == Pool::staging) {
      if (n.phase != Phase::staging) return Admit::staging_closed;
    } else {
      switch (n.phase) {
      case Phase::staging: return Admit::staging_before_production;
      case Phase::withdrawing: return Admit::withdrawing;
      case Phase::withdrawn: return Admit::withdrawn;
      case Phase::production: break;
      }
    }
    return registry_.admit(n.slot_id, now_tick) == SlotRegistry::Admit::admitted
               ? Admit::admitted
               : Admit::registry_refused;
  }

  // Withdrawal with a 24 h notice: the node stops taking new production
  // placements immediately, players already on it stay until they leave,
  // and advance() drains the slot when the notice elapses. An already
  // withdrawing or withdrawn node cannot withdraw twice.
  [[nodiscard]] bool request_withdrawal(const std::string& node_id, std::uint64_t now_tick) {
    advance(now_tick);
    auto it = nodes_.find(node_id);
    if (it == nodes_.end()) return false;
    if (it->second.phase == Phase::withdrawing || it->second.phase == Phase::withdrawn) return false;
    it->second.phase = Phase::withdrawing;
    it->second.withdraw_since = now_tick;
    return true;
  }

  [[nodiscard]] std::optional<Phase> phase_of(const std::string& node_id, std::uint64_t now_tick) {
    advance(now_tick);
    auto it = nodes_.find(node_id);
    if (it == nodes_.end()) return std::nullopt;
    return it->second.phase;
  }

  [[nodiscard]] const Node* node(const std::string& node_id) const {
    auto it = nodes_.find(node_id);
    return it == nodes_.end() ? nullptr : &it->second;
  }

private:
  ByoRegistration& byo_;
  SlotRegistry& registry_;
  std::uint64_t platform_start_ = 0;
  std::map<std::string, Node> nodes_;
};

} // namespace poko::matchmaker
