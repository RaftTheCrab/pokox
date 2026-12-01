// PUB-10: takedown and the market refund rule. A takedown removes a published
// game from routing immediately and permanently in v1 (reinstatement is the
// moderation appeal flow, a separate task) while preserving every release, the
// audit trail and the ledger. The request carries the player-facing reason
// code, a human detail and the actor for the audit; clients only ever see the
// reason code and its sentence.
//
// The exchange is not built yet (EXC tasks), so the takedown owns the refund
// rule but not the posting: spec 09 refunds every open share at the game's
// last price minus the 15% tax, treasury -> player. The pure planner below
// turns a caller-supplied market snapshot into balanced intents — prices in
// milli-Pokoins, floored to whole Pokoins per player — so the ledger never has
// to re-derive the rule, and equal snapshots produce equal plans.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

// Why a game was taken down. The enumerator is the player-facing reason code;
// detail and actor stay in the audit trail.
enum class TakedownReason : std::uint8_t {
  dmca,          // copyright notice or a legal process
  legal_order,   // court or regulator order
  tos_violation, // community-guidelines breach after human review
  malware,       // hostile code found by scan or sandbox
  owner_request, // the developer withdrew the game
};

[[nodiscard]] std::string_view name(TakedownReason reason);

// One player-facing sentence per reason; empty for a value outside the enum.
[[nodiscard]] std::string_view player_explanation(TakedownReason reason);

enum class TakedownError : std::uint8_t {
  none,               // accepted
  unknown_game,       // no such game_id
  already_taken_down, // v1 takedowns are final; a second request is refused
  invalid_reason,     // reason is outside TakedownReason
  empty_detail,       // the audit detail is empty
  empty_actor,        // no actor id to audit
  invalid_price,      // the refund planner needs a positive last price
  invalid_shares,     // a position holds zero shares
  empty_player,       // a position has no player id
  duplicate_player,   // one player appears twice; aggregate the snapshot first
  amount_overflow,    // shares * price * 85 does not fit int64
};

[[nodiscard]] std::string_view name(TakedownError error);

// One plain-language sentence per error; empty for `none`.
[[nodiscard]] std::string_view studio_explanation(TakedownError error);

// Spec 09: refunds pay the last price minus the 15% seller-side tax, from the
// treasury to the player. Basis points make the rule auditable in one integer.
inline constexpr std::uint32_t kTakedownRefundBasisPoints = 8500;

struct TakeDownRequest {
  TakedownReason reason{TakedownReason::dmca};
  std::string detail;   // audit only, never shown to players
  std::string actor_id; // moderator or developer, audit only
  std::uint64_t taken_down_at{0};
};

struct TakedownRecord {
  std::string game_id;
  TakedownReason reason{TakedownReason::dmca};
  std::string detail;
  std::string actor_id;
  std::uint64_t taken_down_at{0};
  std::string live_word; // the pointer at takedown; empty before a first publish
  std::uint32_t refund_basis_points{kTakedownRefundBasisPoints};
};

struct TakeDownResult {
  TakedownError error{TakedownError::none};
  TakedownRecord record;

  [[nodiscard]] bool ok() const { return error == TakedownError::none; }
};

// One row of the market snapshot: a player and the whole shares they hold.
// The exchange (EXC) later supplies this from its share ledger.
struct SharePosition {
  std::string player_id;
  std::uint64_t shares{0};
};

// One balanced refund intent: `share_refund`, treasury -> player.
struct RefundIntent {
  std::string player_id;
  std::uint64_t shares{0};
  std::int64_t pkoins{0}; // whole Pokoins the player receives
};

struct RefundPlan {
  TakedownError error{TakedownError::none};
  std::string game_id;
  std::int64_t last_price_milli{0};  // 3 decimals, as the economy fixes R
  std::vector<RefundIntent> intents; // snapshot order
  std::int64_t total_pkoins{0};      // sum of the credits
  std::int64_t treasury_delta{0};    // -total_pkoins; the pair is balanced

  [[nodiscard]] bool ok() const { return error == TakedownError::none; }
};

// Refunds every open share at last_price_milli * 85 / 100, floored to whole
// Pokoins per player. Zero positions plan an empty, zero plan.
[[nodiscard]] RefundPlan plan_takedown_refunds(
    std::string_view game_id, std::int64_t last_price_milli,
    const std::vector<SharePosition>& positions);

}  // namespace poko::publishing
