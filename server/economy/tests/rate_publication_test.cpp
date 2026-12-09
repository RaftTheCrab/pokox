#include "poko/economy/rate_publication.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "ECO-07 failed: " << message << '\n';
    std::exit(1);
  }
}
bool has(std::string_view text, std::string_view field) {
  return text.find(field) != std::string_view::npos;
}
}  // namespace

int main() {
  using namespace poko::economy;
  RateInputs inputs;
  inputs.spent_7d = 250;
  inputs.minted_7d = 1000;
  inputs.to_void_7d = 600;
  inputs.gini = 0.55;
  inputs.supply = 50'000'000;
  inputs.cap = 100'000'000;

  const auto publication = publish_rate(inputs, "2026-W50");
  check(publication.has_value(), "valid week refused");
  check(publication->quote.rate == 1.0, "neutral inputs changed R");
  for (std::string_view field : {"spent_7d", "minted_7d", "to_void_7d", "gini",
                                 "supply", "cap", "velocity", "sink_share",
                                 "raw", "rate", "near_cap",
                                 "sink_discount_percent", "grant_pokoins"}) {
    check(has(publication->json, field), "an audit field is absent");
  }
  check(publication->json == publish_rate(inputs, "2026-W50")->json,
        "publication is not deterministic");

  inputs.supply = 95'000'000;
  const auto near_cap = publish_rate(inputs, "2026-W51");
  check(near_cap && near_cap->quote.near_cap && near_cap->quote.rate == 0.5,
        "near-cap policy absent from publication");
  check(!publish_rate(inputs, "2026-W00"), "invalid ISO week accepted");
  inputs.supply = inputs.cap + 1;
  check(!publish_rate(inputs, "2026-W52"), "supply above cap accepted");

  std::cout << "ECO-07 R inputs publication passed\n";
}
