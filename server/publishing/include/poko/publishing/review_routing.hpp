// PUB-06: review tier routing (docs/plan/08, "Review tiers"). Every submission
// that passed the automated gate is routed: tier 0 publishes immediately, and
// tiers 1-3 return a queue decision naming the tier and the signal that put it
// there. Routing is a pure function of the signals the caller observed — the
// automated scan, whether this is the game's first release, the capability
// ceiling beyond the platform default grant, declared marketplace / Exchange /
// user-text use, and moderation history. The 50/day platform-wide review queue
// and its D1 table are moderation infrastructure; this module only decides
// where an accepted submission goes.
//
// Precedence, highest first: an unclean scan (tier 3, defense in depth — the
// submission gate normally rejects it first), a report spike or prior
// violation (tier 3), marketplace / Exchange / user text (tier 2), Net, Crypto
// or Storage capabilities beyond the default grant (tier 1), otherwise tier 0.
#pragma once

#include "poko/publishing/release_registry.hpp"

#include <cstdint>
#include <string_view>

namespace poko::publishing {

enum class ReviewTier : std::uint8_t { tier0, tier1, tier2, tier3 };
enum class ReviewAction : std::uint8_t { auto_publish, queue };
enum class ReviewReason : std::uint8_t {
  clean_first_publish,     // tier 0: nothing sensitive, first release
  clean_update,            // tier 0: nothing sensitive, update
  sensitive_capabilities,  // tier 1: Net, Crypto or Storage beyond defaults
  marketplace,             // tier 2
  exchange,                // tier 2
  user_text,               // tier 2
  prior_violation,         // tier 3
  report_spike,            // tier 3
  unclean_submission,      // tier 3: the automated scan did not pass
};

struct ReviewSignals {
  bool clean_scan{true};    // the submission gate's scan passed
  bool first_publish{true}; // the game has no live release yet
  // Declared capability ceiling minus the platform default grant (MUT-36
  // bits; only the Net, Crypto and Storage bits below are sensitive).
  std::uint32_t capabilities{0};
  bool uses_marketplace{false};
  bool uses_exchange{false};
  bool stores_user_text{false};
  std::uint32_t prior_violations{0};
  bool report_spike{false};
};

// The three sensitive capability bits, mirrored from poko/mute/hostcall.hpp
// (capability_net, capability_crypto, capability_storage).
inline constexpr std::uint32_t kSensitiveCapabilities = (1u << 0) | (1u << 2) | (1u << 5);

struct ReviewDecision {
  ReviewTier tier{ReviewTier::tier0};
  ReviewAction action{ReviewAction::auto_publish};
  ReviewReason reason{ReviewReason::clean_first_publish};
  std::uint32_t sensitive_capabilities{0}; // the tier-1 bits that triggered

  [[nodiscard]] bool auto_publishes() const { return action == ReviewAction::auto_publish; }
};

[[nodiscard]] ReviewDecision route(const ReviewSignals& signals);

// "tier0".."tier3", "auto_publish"/"queue", and the reason in snake_case.
[[nodiscard]] std::string_view name(ReviewTier tier);
[[nodiscard]] std::string_view name(ReviewAction action);
[[nodiscard]] std::string_view name(ReviewReason reason);

// One plain-language sentence for a decision, in the same voice as the
// submission gate's Studio explanations.
[[nodiscard]] std::string_view studio_explanation(const ReviewDecision& decision);

// The Worker's hand-off: tier 0 publishes through the registry; every other
// tier returns the queue decision and leaves the registry untouched.
struct RoutedPublish {
  ReviewDecision decision;
  PublishResult publish; // stays default (error none) when the release queued

  [[nodiscard]] bool published() const {
    return decision.auto_publishes() && publish.ok();
  }
};

[[nodiscard]] RoutedPublish route_and_publish(ReleaseRegistry& registry,
                                              std::string_view game_id,
                                              const PublishRequest& request,
                                              const ReviewSignals& signals);

}  // namespace poko::publishing
