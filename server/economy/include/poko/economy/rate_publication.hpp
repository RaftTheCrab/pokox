// ECO-07: R inputs published.
//
// ECO-05's audit_json publishes the derived velocity, Gini and sink share but
// not the raw seven-day spend, mint and void totals or the supply and cap they
// came from, so a player cannot recompute R independently. This header adds
// the full publication record and a verifier that recomputes R from the
// published inputs and reports the first field that disagrees.
//
// Header-only and side-effect free: it calls compute_rate and nothing else.
#pragma once

#include "poko/economy/rate.hpp"

#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace poko::economy {

inline constexpr std::string_view kRateFormula =
    "R = clamp(0.5, 1.5, 1 + 0.4*(0.25 - velocity) - 0.3*(gini - 0.55) "
    "- 0.3*max(0, 0.6 - sink_share)); velocity = spent_7d/minted_7d; "
    "sink_share = to_void_7d/minted_7d; R = 0.5 when supply >= 0.95*cap";

struct PublishedRate {
  std::string iso_week;
  RateInputs inputs;
  RateQuote quote;
};

enum class RateAuditError : std::uint8_t {
  none,
  empty_week,
  invalid_input,       // a negative total, or a non-positive cap
  rate_mismatch,       // published R differs from R recomputed from inputs
  raw_mismatch,        // published raw value differs
  near_cap_mismatch,   // published near-cap flag differs
  discount_mismatch,   // published sink discount differs
  grant_mismatch,      // published weekly grant differs
};

[[nodiscard]] inline std::string_view name(RateAuditError error) {
  switch (error) {
    case RateAuditError::none: return "none";
    case RateAuditError::empty_week: return "empty_week";
    case RateAuditError::invalid_input: return "invalid_input";
    case RateAuditError::rate_mismatch: return "rate_mismatch";
    case RateAuditError::raw_mismatch: return "raw_mismatch";
    case RateAuditError::near_cap_mismatch: return "near_cap_mismatch";
    case RateAuditError::discount_mismatch: return "discount_mismatch";
    case RateAuditError::grant_mismatch: return "grant_mismatch";
  }
  return "unknown";
}

namespace rate_publication_detail {
inline double round3(double value) { return std::round(value * 1000.0) / 1000.0; }
inline bool same3(double a, double b) { return std::fabs(round3(a) - round3(b)) < 1e-9; }
}  // namespace rate_publication_detail

// Computes R and keeps the inputs it came from.
[[nodiscard]] inline PublishedRate publish_rate(const RateInputs& inputs,
                                                std::string_view iso_week) {
  return PublishedRate{std::string(iso_week), inputs, compute_rate(inputs)};
}

// Recomputes R from the published inputs and compares every published output.
[[nodiscard]] inline RateAuditError audit_published_rate(const PublishedRate& published) {
  using rate_publication_detail::same3;
  if (published.iso_week.empty()) return RateAuditError::empty_week;
  const RateInputs& in = published.inputs;
  if (in.spent_7d < 0 || in.minted_7d < 0 || in.to_void_7d < 0 || in.supply < 0 ||
      in.cap <= 0 || !std::isfinite(in.gini)) {
    return RateAuditError::invalid_input;
  }

  const RateQuote again = compute_rate(in);
  const RateQuote& claimed = published.quote;
  if (!same3(again.rate, claimed.rate)) return RateAuditError::rate_mismatch;
  if (!same3(again.raw, claimed.raw)) return RateAuditError::raw_mismatch;
  if (again.near_cap != claimed.near_cap) return RateAuditError::near_cap_mismatch;
  if (again.sink_discount_percent != claimed.sink_discount_percent) {
    return RateAuditError::discount_mismatch;
  }
  if (again.grant_pokoins() != claimed.grant_pokoins()) return RateAuditError::grant_mismatch;
  return RateAuditError::none;
}

// The public weekly record: raw inputs, derived ratios, outputs and the
// formula. Classic locale so a comma-decimal host never changes the bytes.
// Gini is published to six decimals so a recompute lands on the same R.
[[nodiscard]] inline std::string published_inputs_json(const PublishedRate& published) {
  using rate_publication_detail::round3;
  const RateInputs& in = published.inputs;
  const RateQuote& q = published.quote;

  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::fixed;
  out << R"({"iso_week":")" << published.iso_week << R"(","inputs":{)"
      << R"("spent_7d":)" << in.spent_7d
      << R"(,"minted_7d":)" << in.minted_7d
      << R"(,"to_void_7d":)" << in.to_void_7d
      << R"(,"gini":)" << std::setprecision(6) << in.gini
      << R"(,"supply":)" << in.supply
      << R"(,"cap":)" << in.cap << "}";
  out << std::setprecision(3)
      << R"(,"derived":{"velocity":)" << q.velocity
      << R"(,"gini":)" << q.gini
      << R"(,"sink_share":)" << q.sink_share << "}"
      << R"(,"rate":)" << q.rate
      << R"(,"raw":)" << round3(q.raw)
      << R"(,"near_cap":)" << (q.near_cap ? "true" : "false")
      << R"(,"sink_discount_percent":)" << q.sink_discount_percent
      << R"(,"grant_pokoins":)" << q.grant_pokoins()
      << R"(,"formula":")" << kRateFormula << R"("})";
  return out.str();
}

}  // namespace poko::economy
