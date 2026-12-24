// PUB-06: tier 0 publishes automatically, tiers 1-3 queue with the tier and
// the signal that put them there, precedence picks the highest-risk tier, and
// a queued decision leaves the registry untouched.
#include "poko/publishing/review_routing.hpp"

#include <cstdint>
#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                       \
  do {                                                    \
    if (!(cond)) {                                        \
      std::fprintf(stderr, "FAIL line %d: %s\n",          \
                   __LINE__, #cond);                      \
      ++failures;                                         \
    }                                                     \
  } while (false)

constexpr std::uint32_t kNet = 1u << 0;
constexpr std::uint32_t kStorage = 1u << 2;
constexpr std::uint32_t kCrypto = 1u << 5;
constexpr std::uint32_t kPhysics = 1u << 1;

std::string hex64(char seed) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (int i = 0; i < 64; ++i) {
    out.push_back(kDigits[(static_cast<unsigned>(seed) + i * 7) % 16]);
  }
  return out;
}

poko::publishing::PublishRequest request_for(const std::string& word,
                                             const std::string& word_key,
                                             const std::string& previous_word) {
  poko::publishing::PublishRequest request;
  request.word = word;
  request.word_key = word_key;
  request.pkx_cid = hex64('a');
  request.pkb_hash = hex64('b');
  request.source_cid = hex64('c');
  request.developer_sig = std::string(128, 'd');
  request.registry_sig = std::string(128, 'e');
  request.previous_word = previous_word;
  request.published_at = 1'700'000'100;
  return request;
}

const std::string kKey1 = std::string(24, '0') + "abcdef01";

}  // namespace

int main() {
  using namespace poko::publishing;

  // --- tier 0: clean, nothing sensitive ---
  ReviewSignals clean;
  const ReviewDecision first = route(clean);
  CHECK(first.tier == ReviewTier::tier0);
  CHECK(first.action == ReviewAction::auto_publish);
  CHECK(first.reason == ReviewReason::clean_first_publish);
  CHECK(first.auto_publishes());

  clean.first_publish = false;
  const ReviewDecision update = route(clean);
  CHECK(update.tier == ReviewTier::tier0);
  CHECK(update.reason == ReviewReason::clean_update);

  // Physics and the rest of the mask are not sensitive.
  clean.capabilities = kPhysics | (1u << 3) | (1u << 9);
  CHECK(route(clean).tier == ReviewTier::tier0);

  // --- tier 1: each sensitive capability queues ---
  for (const std::uint32_t bit : {kNet, kStorage, kCrypto}) {
    ReviewSignals sensitive = clean;
    sensitive.capabilities = bit;
    const ReviewDecision decision = route(sensitive);
    CHECK(decision.tier == ReviewTier::tier1);
    CHECK(decision.action == ReviewAction::queue);
    CHECK(decision.reason == ReviewReason::sensitive_capabilities);
    CHECK(decision.sensitive_capabilities == bit);
    CHECK(!decision.auto_publishes());
  }
  ReviewSignals mixed = clean;
  mixed.capabilities = kPhysics | kCrypto;
  CHECK(route(mixed).sensitive_capabilities == kCrypto);

  // --- tier 2: marketplace, Exchange, user text ---
  ReviewSignals market = clean;
  market.uses_marketplace = true;
  CHECK(route(market).reason == ReviewReason::marketplace);
  CHECK(route(market).tier == ReviewTier::tier2);
  ReviewSignals swap = clean;
  swap.uses_exchange = true;
  CHECK(route(swap).reason == ReviewReason::exchange);
  ReviewSignals text = clean;
  text.stores_user_text = true;
  CHECK(route(text).reason == ReviewReason::user_text);
  market.uses_exchange = true;
  market.stores_user_text = true;
  CHECK(route(market).reason == ReviewReason::marketplace);  // first in the tier wins

  // --- tier 3: moderation signals and a failed scan ---
  ReviewSignals violation = clean;
  violation.prior_violations = 1;
  CHECK(route(violation).tier == ReviewTier::tier3);
  CHECK(route(violation).reason == ReviewReason::prior_violation);
  ReviewSignals spike = clean;
  spike.report_spike = true;
  CHECK(route(spike).reason == ReviewReason::report_spike);
  ReviewSignals unclean = clean;
  unclean.clean_scan = false;
  CHECK(route(unclean).reason == ReviewReason::unclean_submission);
  unclean.report_spike = true;
  unclean.prior_violations = 2;
  CHECK(route(unclean).reason == ReviewReason::unclean_submission);  // highest precedence

  // --- precedence across tiers ---
  spike.uses_marketplace = true;
  spike.capabilities = kNet;
  CHECK(route(spike).tier == ReviewTier::tier3);
  market.capabilities = kNet;
  CHECK(route(market).tier == ReviewTier::tier2);
  CHECK(route(market).reason == ReviewReason::marketplace);

  // --- naming and explanations ---
  CHECK(name(ReviewTier::tier2) == "tier2");
  CHECK(name(ReviewAction::queue) == "queue");
  CHECK(name(ReviewReason::report_spike) == "report_spike");
  CHECK(name(static_cast<ReviewTier>(9)) == "unknown");
  CHECK(name(static_cast<ReviewAction>(7)) == "unknown");
  CHECK(name(static_cast<ReviewReason>(99)) == "unknown");
  for (const ReviewTier tier : {ReviewTier::tier0, ReviewTier::tier1, ReviewTier::tier2,
                                ReviewTier::tier3}) {
    ReviewDecision decision;
    decision.tier = tier;
    decision.reason = static_cast<ReviewReason>(static_cast<std::uint8_t>(tier) + 1);
    CHECK(!studio_explanation(decision).empty());
  }

  // --- the Worker hand-off: tier 0 publishes, others queue ---
  ReleaseRegistry registry;
  CHECK(registry.register_game("game", "dev", {0x01}, 1) == RegistryError::none);

  const RoutedPublish auto_ok = route_and_publish(
      registry, "game", request_for("publish", kKey1, ""), clean);
  CHECK(auto_ok.published());
  CHECK(auto_ok.publish.release.position == 1);
  CHECK(registry.resolve_live("game").release.word == "publish");

  ReviewSignals queued = clean;
  queued.uses_marketplace = true;
  const RoutedPublish held = route_and_publish(
      registry, "game", request_for("Update!", kKey1, "publish"), queued);
  CHECK(!held.published());
  CHECK(held.decision.action == ReviewAction::queue);
  CHECK(held.publish.error == RegistryError::none);  // nothing attempted
  CHECK(registry.history("game").size() == 1);       // registry untouched
  CHECK(registry.resolve_live("game").release.word == "publish");

  const RoutedPublish bad_request = route_and_publish(
      registry, "game", request_for("", kKey1, ""), clean);
  CHECK(bad_request.decision.auto_publishes());
  CHECK(bad_request.publish.error == RegistryError::empty_word);
  CHECK(!bad_request.published());

  if (failures == 0) {
    std::fprintf(stdout, "review_routing_test: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "review_routing_test: %d check(s) failed\n", failures);
  return 1;
}
