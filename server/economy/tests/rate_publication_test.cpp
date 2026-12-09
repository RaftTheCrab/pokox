// ECO-07 acceptance: every R input is published and R can be recomputed from
// the published record alone.
#include "poko/economy/rate_publication.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace poko::economy;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "ECO-07 failed: " << message << '\n';
    std::exit(1);
  }
}

bool contains(const std::string& haystack, std::string_view needle) {
  return haystack.find(needle) != std::string::npos;
}

RateInputs neutral_week() {
  RateInputs inputs;
  inputs.spent_7d = 250;
  inputs.minted_7d = 1000;
  inputs.to_void_7d = 600;
  inputs.gini = 0.55;
  inputs.supply = 1'000'000;
  inputs.cap = kSupplyCap;
  return inputs;
}

}  // namespace

int main() {
  // Neutral week: every term is at target, so R is exactly 1.
  const PublishedRate neutral = publish_rate(neutral_week(), "2026-W50");
  check(audit_published_rate(neutral) == RateAuditError::none, "neutral audit");
  check(neutral.quote.grant_pokoins() == 1500, "neutral grant");

  const std::string json = published_inputs_json(neutral);
  for (std::string_view field :
       {R"("iso_week":"2026-W50")", R"("spent_7d":250)", R"("minted_7d":1000)",
        R"("to_void_7d":600)", R"("gini":0.550000)", R"("supply":1000000)",
        R"("cap":100000000)", R"("velocity":0.250)", R"("sink_share":0.600)",
        R"("rate":1.000)", R"("raw":1.000)", R"("near_cap":false)",
        R"("sink_discount_percent":0)", R"("grant_pokoins":1500)", R"("formula":")"}) {
    if (!contains(json, field)) {
      std::cerr << "missing " << field << " in " << json << '\n';
      std::exit(1);
    }
  }
  check(json.front() == '{' && json.back() == '}', "json object framing");

  // Tampering with the published rate is caught.
  PublishedRate forged_rate = neutral;
  forged_rate.quote.rate = 1.2;
  check(audit_published_rate(forged_rate) == RateAuditError::rate_mismatch, "forged rate");

  // Tampering with an input while keeping the old outputs is caught too:
  // spent 500 of 1000 gives velocity 0.5, raw 0.9.
  PublishedRate forged_input = neutral;
  forged_input.inputs.spent_7d = 500;
  check(audit_published_rate(forged_input) == RateAuditError::rate_mismatch, "forged input");

  // Near the cap R is forced to the floor and sinks are discounted.
  RateInputs near_cap = neutral_week();
  near_cap.supply = 96'000'000;
  const PublishedRate capped = publish_rate(near_cap, "2026-W51");
  check(capped.quote.near_cap && capped.quote.rate == kRateFloor, "near cap floor");
  check(capped.quote.sink_discount_percent == 10, "near cap discount");
  check(audit_published_rate(capped) == RateAuditError::none, "near cap audit");
  check(contains(published_inputs_json(capped), R"("near_cap":true)"), "near cap json");

  PublishedRate forged_flag = capped;
  forged_flag.quote.near_cap = false;
  check(audit_published_rate(forged_flag) == RateAuditError::near_cap_mismatch,
        "forged near-cap flag");

  PublishedRate forged_discount = capped;
  forged_discount.quote.sink_discount_percent = 0;
  check(audit_published_rate(forged_discount) == RateAuditError::discount_mismatch,
        "forged discount");

  // A zero-mint week is neutral and still auditable.
  RateInputs quiet = neutral_week();
  quiet.spent_7d = 0;
  quiet.minted_7d = 0;
  quiet.to_void_7d = 0;
  const PublishedRate quiet_rate = publish_rate(quiet, "2026-W52");
  check(audit_published_rate(quiet_rate) == RateAuditError::none, "zero-mint audit");
  check(contains(published_inputs_json(quiet_rate), R"("minted_7d":0)"), "zero mint published");

  // Invalid records are refused before any recompute.
  PublishedRate no_week = neutral;
  no_week.iso_week.clear();
  check(audit_published_rate(no_week) == RateAuditError::empty_week, "empty week");
  PublishedRate negative = neutral;
  negative.inputs.minted_7d = -1;
  check(audit_published_rate(negative) == RateAuditError::invalid_input, "negative input");
  PublishedRate no_cap = neutral;
  no_cap.inputs.cap = 0;
  check(audit_published_rate(no_cap) == RateAuditError::invalid_input, "zero cap");

  check(name(RateAuditError::grant_mismatch) == "grant_mismatch", "error names");

  std::cout << "ECO-07 R inputs published and recomputable\n";
}
