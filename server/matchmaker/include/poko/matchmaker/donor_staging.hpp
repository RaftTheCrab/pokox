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
//
// COM-05: donor anti-capture (spec 18 "Anti-capture: max 10 nodes per
// entity, geo-tagged and capacity-capped"; queue row COM-05 acceptance
// "Ten nodes max per entity"). One verified entity — the portal account
// the caller passes in, so sybil resistance stays identity's job, not
// this module's — holds at most ten active nodes; the eleventh is refused
// before the registration gate, so a refused enrollment consumes no nonce
// and writes no slot. Every node must carry both ids and a geo tag, and its
// declared capacity is bounded by the per-slot player cap (20) and by the
// signed request's max_players, then enforced at admission: a node seats no
// more players than it declared. Withdrawal
// frees the entity's seat in the count once the 24 h notice has run and
// the slot is drained — the cap limits held supply, not lifetime joins.
// A node id stays bound to the entity that first enrolled it, so supply
// cannot be moved between accounts to reset attribution.
#pragma once

#include "poko/matchmaker/byo_registration.hpp"

#include <cstddef>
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
  static constexpr std::uint32_t kMaxNodesPerEntity = 10;                    // anti-capture
  static constexpr std::uint32_t kMaxNodeCapacity = SlotRegistry::kMaxPlayersPerSlot;
  static constexpr std::size_t kMaxGeoTagLength = 64; // bounds caller-supplied tags

  enum class Phase : std::uint8_t { staging, production, withdrawing, withdrawn };
  enum class Pool : std::uint8_t { staging, production };

  struct Node {
    std::string node_id;
    std::string entity_id; // the verified donor account that holds this node
    std::string game_id;
    std::string slot_id;
    std::string geo;                    // required geo tag (spec 18)
    std::uint32_t capacity = 0;         // declared players, 1..kMaxNodeCapacity
    bool trusted = false;
    std::uint64_t staged_since = 0;
    std::uint64_t withdraw_since = 0;
    Phase phase = Phase::staging;
  };

  // One enrollment, field-named: entity and geo are separate strings that
  // a positional call could silently swap, and the signed registration is
  // the BAK-13 request the gate verifies.
  struct Enrollment {
    std::string node_id;
    std::string entity_id;
    std::string geo;
    std::uint32_t capacity = 0;
    bool trusted = false; // COM-03 ladder rung, passed by the caller
    ByoRegistration::Request registration;
    std::string developer_key_id;
    std::uint64_t now_tick = 0;
  };

  // A held-supply view for the anti-capture audit: active nodes (every
  // phase but withdrawn) and the players they claim.
  struct EntityUsage {
    std::uint32_t nodes = 0;
    std::uint32_t capacity = 0;
  };

  // `platform_start_tick` anchors the 30-day trusted-only rollout window.
  DonorStaging(ByoRegistration& byo, SlotRegistry& registry, std::uint64_t platform_start_tick = 0)
      : byo_(byo), registry_(registry), platform_start_(platform_start_tick) {}

  // Enroll a donor node. Fail-closed and in order: the node's identity and
  // the request's own validity (both ids present, geo tag, declared capacity
  // within both the per-slot cap and the signed request's max_players) are
  // settled first, then the rollout trust check and the per-entity cap, and
  // only then the registration gate — so a refused enrollment writes neither
  // a node nor a slot, and consumes no nonce. A registration refused by
  // BAK-13 (bad signature, replayed nonce, unchallenged endpoint) writes
  // nothing either.
  enum class Enroll : std::uint8_t {
    staged,
    invalid_identity,    // empty node id or entity id
    trusted_only_rollout,
    duplicate_node,
    node_owned_by_other, // a node id stays with the entity that first enrolled it
    geo_required,        // empty or over kMaxGeoTagLength
    capacity_out_of_range,
    capacity_exceeds_registration, // declared seats are not covered by the signed request
    entity_node_cap,     // ten active nodes per entity
    registration_refused,
  };
  [[nodiscard]] Enroll enroll(const Enrollment& e) {
    if (e.node_id.empty() || e.entity_id.empty()) return Enroll::invalid_identity;
    auto it = nodes_.find(e.node_id);
    if (it != nodes_.end()) {
      if (it->second.phase != Phase::withdrawn) return Enroll::duplicate_node;
      if (it->second.entity_id != e.entity_id) return Enroll::node_owned_by_other;
    }
    if (e.geo.empty() || e.geo.size() > kMaxGeoTagLength) return Enroll::geo_required;
    if (e.capacity == 0 || e.capacity > kMaxNodeCapacity) return Enroll::capacity_out_of_range;
    if (e.capacity > e.registration.max_players) return Enroll::capacity_exceeds_registration;
    if (e.now_tick < platform_start_ + kTrustedRolloutTicks && !e.trusted) return Enroll::trusted_only_rollout;
    if (entity_usage(e.entity_id).nodes >= kMaxNodesPerEntity) return Enroll::entity_node_cap;
    if (byo_.register_slot(e.registration, e.developer_key_id, e.now_tick) !=
        ByoRegistration::Register::registered)
      return Enroll::registration_refused;

    Node n;
    n.node_id = e.node_id;
    n.entity_id = e.entity_id;
    n.game_id = e.registration.game_id;
    n.slot_id = ByoRegistration::slot_id_for(e.registration);
    n.geo = e.geo;
    n.capacity = e.capacity;
    n.trusted = e.trusted;
    n.staged_since = e.now_tick;
    n.phase = Phase::staging;
    nodes_[e.node_id] = n;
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
    node_capacity_full, // the node seats no more than its declared capacity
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
    // advance() above already expired stale slots, so this read is current.
    const auto* slot = registry_.find(n.slot_id);
    if (slot != nullptr && slot->players >= n.capacity) return Admit::node_capacity_full;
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

  // Held supply for one entity: every node it still holds (withdrawing
  // nodes count until the notice runs out and the slot is drained). The
  // scan is over verified enrollments only, on an enrollment or audit
  // path, so it stays cheap without a second counter that could drift.
  [[nodiscard]] EntityUsage entity_usage(const std::string& entity_id) const {
    EntityUsage usage;
    for (const auto& entry : nodes_) {
      const Node& n = entry.second;
      if (n.entity_id != entity_id || n.phase == Phase::withdrawn) continue;
      ++usage.nodes;
      usage.capacity += n.capacity;
    }
    return usage;
  }

private:
  ByoRegistration& byo_;
  SlotRegistry& registry_;
  std::uint64_t platform_start_ = 0;
  std::map<std::string, Node> nodes_;
};

} // namespace poko::matchmaker
