#include "poko/publishing/review_routing.hpp"

#include <algorithm>

namespace poko::publishing {

ReviewDecision route(const ReviewSignals& signals) {
  ReviewDecision decision;
  decision.sensitive_capabilities = signals.capabilities & kSensitiveCapabilities;

  if (!signals.clean_scan) {
    decision.tier = ReviewTier::tier3;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::unclean_submission;
    return decision;
  }
  if (signals.report_spike) {
    decision.tier = ReviewTier::tier3;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::report_spike;
    return decision;
  }
  if (signals.prior_violations > 0) {
    decision.tier = ReviewTier::tier3;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::prior_violation;
    return decision;
  }
  if (signals.uses_marketplace) {
    decision.tier = ReviewTier::tier2;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::marketplace;
    return decision;
  }
  if (signals.uses_exchange) {
    decision.tier = ReviewTier::tier2;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::exchange;
    return decision;
  }
  if (signals.stores_user_text) {
    decision.tier = ReviewTier::tier2;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::user_text;
    return decision;
  }
  if (decision.sensitive_capabilities != 0) {
    decision.tier = ReviewTier::tier1;
    decision.action = ReviewAction::queue;
    decision.reason = ReviewReason::sensitive_capabilities;
    return decision;
  }
  decision.tier = ReviewTier::tier0;
  decision.action = ReviewAction::auto_publish;
  decision.reason = signals.first_publish ? ReviewReason::clean_first_publish
                                          : ReviewReason::clean_update;
  return decision;
}

std::string_view name(ReviewTier tier) {
  static constexpr std::string_view kNames[] = {"tier0", "tier1", "tier2", "tier3"};
  const auto index = static_cast<std::size_t>(tier);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view name(ReviewAction action) {
  switch (action) {
    case ReviewAction::auto_publish: return "auto_publish";
    case ReviewAction::queue: return "queue";
  }
  return "unknown";
}

std::string_view name(ReviewReason reason) {
  static constexpr std::string_view kNames[] = {
      "clean_first_publish", "clean_update",  "sensitive_capabilities",
      "marketplace",         "exchange",      "user_text",
      "prior_violation",     "report_spike",  "unclean_submission",
  };
  const auto index = static_cast<std::size_t>(reason);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(const ReviewDecision& decision) {
  switch (decision.reason) {
    case ReviewReason::clean_first_publish:
      return "Clean scan with no sensitive capabilities on the first release; published automatically.";
    case ReviewReason::clean_update:
      return "Clean scan with no sensitive capabilities; published automatically.";
    case ReviewReason::sensitive_capabilities:
      return "Declares Net, Crypto or Storage capabilities beyond the platform default; a human reviews before release.";
    case ReviewReason::marketplace:
      return "Uses the marketplace; a human must review before release.";
    case ReviewReason::exchange:
      return "Uses the Exchange; a human must review before release.";
    case ReviewReason::user_text:
      return "Stores user text; a human must review before release.";
    case ReviewReason::prior_violation:
      return "The game has a prior violation; a senior moderator reviews before release.";
    case ReviewReason::report_spike:
      return "Reports on the game are spiking; a senior moderator reviews before release.";
    case ReviewReason::unclean_submission:
      return "The automated scan did not pass; a senior moderator reviews before release.";
  }
  return "The submission was routed to review for an unknown reason.";
}

RoutedPublish route_and_publish(ReleaseRegistry& registry, std::string_view game_id,
                                const PublishRequest& request,
                                const ReviewSignals& signals) {
  RoutedPublish outcome;
  outcome.decision = route(signals);
  if (!outcome.decision.auto_publishes()) return outcome;
  outcome.publish = registry.publish(game_id, request);
  return outcome;
}

}  // namespace poko::publishing
