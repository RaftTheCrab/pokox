// ECO-05: weekly rate R from the spend velocity, Gini and sink share.
#include "poko/economy/rate.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace poko::economy {

namespace {

double ratio(std::int64_t part, std::int64_t whole) {
  if (whole <= 0) return 0.0;
  return static_cast<double>(part) / static_cast<double>(whole);
}

double round3(double value) { return std::round(value * 1000.0) / 1000.0; }

}  // namespace

std::int64_t RateQuote::grant_pokoins() const {
  return std::llround(static_cast<double>(kWeeklyGrantAtOne) * rate);
}

std::int64_t RateQuote::grant_rate_milli() const {
  return std::llround(rate * 1000.0);
}

RateQuote compute_rate(const RateInputs& inputs) {
  RateQuote quote;
  quote.gini = std::clamp(inputs.gini, 0.0, 1.0);
  // A week with no mint is neutral for both ratios rather than a division by
  // zero; the published inputs still show the zero.
  quote.velocity = inputs.minted_7d > 0
                       ? ratio(inputs.spent_7d, inputs.minted_7d)
                       : kTargetVelocity;
  quote.sink_share = inputs.minted_7d > 0
                         ? ratio(inputs.to_void_7d, inputs.minted_7d)
                         : kTargetSinkShare;

  const double low_sink = std::max(0.0, kTargetSinkShare - quote.sink_share);
  quote.raw = 1.0 + 0.4 * (kTargetVelocity - quote.velocity) -
              0.3 * (quote.gini - kTargetGini) - 0.3 * low_sink;

  quote.rate = round3(std::clamp(quote.raw, kRateFloor, kRateCeiling));

  const double cap = static_cast<double>(inputs.cap);
  quote.near_cap = cap > 0.0 && static_cast<double>(inputs.supply) >=
                                   cap * kNearCapShare;
  if (quote.near_cap) {
    quote.rate = kRateFloor;
    quote.sink_discount_percent = 10;
  }
  return quote;
}

std::string audit_json(const RateQuote& quote, std::string_view iso_week) {
  std::ostringstream out;
  // H4: a default stream adopts the process-global locale, so a host that
  // installs a comma-decimal locale would publish "rate":0,750 and break the
  // audit record. The published JSON is defined in the classic locale.
  out.imbue(std::locale::classic());
  out << std::fixed << std::setprecision(3);
  out << R"({"iso_week":")" << iso_week << R"(","rate":)" << quote.rate
      << R"(,"raw":)" << round3(quote.raw)
      << R"(,"velocity":)" << quote.velocity
      << R"(,"gini":)" << quote.gini
      << R"(,"sink_share":)" << quote.sink_share
      << R"(,"near_cap":)" << (quote.near_cap ? "true" : "false")
      << R"(,"sink_discount_percent":)" << quote.sink_discount_percent
      << R"(,"grant_pokoins":)" << quote.grant_pokoins() << "}";
  return out.str();
}

}  // namespace poko::economy
