#include "poko/publishing/takedown.hpp"

#include <cstddef>
#include <limits>
#include <string>
#include <unordered_set>

namespace poko::publishing {

std::string_view name(TakedownReason reason) {
  switch (reason) {
    case TakedownReason::dmca:
      return "dmca";
    case TakedownReason::legal_order:
      return "legal_order";
    case TakedownReason::tos_violation:
      return "tos_violation";
    case TakedownReason::malware:
      return "malware";
    case TakedownReason::owner_request:
      return "owner_request";
  }
  return "unknown";
}

std::string_view player_explanation(TakedownReason reason) {
  switch (reason) {
    case TakedownReason::dmca:
      return "This game was removed after a copyright notice.";
    case TakedownReason::legal_order:
      return "This game was removed to comply with a legal order.";
    case TakedownReason::tos_violation:
      return "This game was removed for breaking the community guidelines.";
    case TakedownReason::malware:
      return "This game was removed because it contained harmful code.";
    case TakedownReason::owner_request:
      return "The developer withdrew this game.";
  }
  return {};
}

std::string_view name(TakedownError error) {
  static constexpr std::string_view kNames[] = {
      "none",           "unknown_game",   "already_taken_down",
      "invalid_reason", "empty_detail",   "empty_actor",
      "invalid_price",  "invalid_shares", "empty_player",
      "duplicate_player", "amount_overflow",
  };
  const auto index = static_cast<std::size_t>(error);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(TakedownError error) {
  switch (error) {
    case TakedownError::none:
      return {};
    case TakedownError::unknown_game:
      return "No game is registered under that id.";
    case TakedownError::already_taken_down:
      return "That game was already taken down; reinstatement is an appeal, not a new takedown.";
    case TakedownError::invalid_reason:
      return "The takedown reason is not one of the published reason codes.";
    case TakedownError::empty_detail:
      return "A takedown needs a human-readable detail for the audit trail.";
    case TakedownError::empty_actor:
      return "A takedown needs the id of who ordered it for the audit trail.";
    case TakedownError::invalid_price:
      return "The refund plan needs a positive last share price.";
    case TakedownError::invalid_shares:
      return "Every open position in the snapshot must hold at least one share.";
    case TakedownError::empty_player:
      return "Every open position in the snapshot needs a player id.";
    case TakedownError::duplicate_player:
      return "The snapshot lists one player twice; aggregate the positions first.";
    case TakedownError::amount_overflow:
      return "The share count and last price are too large to refund in int64 Pokoins.";
  }
  return "The takedown was refused for an unknown reason.";
}

RefundPlan plan_takedown_refunds(std::string_view game_id,
                                 std::int64_t last_price_milli,
                                 const std::vector<SharePosition>& positions) {
  RefundPlan plan;
  plan.game_id = std::string(game_id);
  plan.last_price_milli = last_price_milli;
  if (last_price_milli <= 0) {
    plan.error = TakedownError::invalid_price;
    return plan;
  }
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  const std::uint64_t price = static_cast<std::uint64_t>(last_price_milli);
  std::unordered_set<std::string> seen;
  for (const SharePosition& position : positions) {
    if (position.player_id.empty()) {
      plan.error = TakedownError::empty_player;
      return plan;
    }
    if (position.shares == 0) {
      plan.error = TakedownError::invalid_shares;
      return plan;
    }
    if (!seen.insert(position.player_id).second) {
      plan.error = TakedownError::duplicate_player;
      return plan;
    }
    if (position.shares > static_cast<std::uint64_t>(kMax / 85) / price) {
      plan.error = TakedownError::amount_overflow;
      return plan;
    }
    // last_price_milli * 85 / 100000 is the 85% per-share refund in whole
    // Pokoins; multiply by shares first so the whole position floors once.
    RefundIntent intent;
    intent.player_id = position.player_id;
    intent.shares = position.shares;
    intent.pkoins = static_cast<std::int64_t>(position.shares) *
                    last_price_milli * 85 / 100000;
    plan.total_pkoins += intent.pkoins;
    plan.intents.push_back(std::move(intent));
  }
  plan.treasury_delta = -plan.total_pkoins;
  return plan;
}

}  // namespace poko::publishing
