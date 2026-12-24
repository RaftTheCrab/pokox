// ECO-05: the weekly dynamic rate R and its audit publication (spec 09).
// R = clamp(0.5, 1.5, raw) with
//   raw = 1 + 0.4*(0.25 - velocity) - 0.3*(gini - 0.55)
//           - 0.3*max(0, 0.6 - sinkShare)
// rounded to three decimals and published with every input for audit.
#pragma once

#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace poko::economy {

inline constexpr std::int64_t kWeeklyGrantAtOne = 1500;
inline constexpr double kRateFloor = 0.5;
inline constexpr double kRateCeiling = 1.5;
inline constexpr double kTargetVelocity = 0.25;
inline constexpr double kTargetGini = 0.55;
inline constexpr double kTargetSinkShare = 0.6;

struct RateInputs {
  std::int64_t spent_7d = 0;
  std::int64_t minted_7d = 0;
  std::int64_t to_void_7d = 0;
  double gini = kTargetGini;
  std::int64_t supply = 0;
  std::int64_t cap = kSupplyCap;
};

struct RateQuote {
  double velocity = kTargetVelocity;
  double gini = kTargetGini;
  double sink_share = kTargetSinkShare;
  double raw = 1.0;
  double rate = 1.0;
  bool near_cap = false;
  int sink_discount_percent = 0;

  std::int64_t grant_pokoins() const;
  std::int64_t grant_rate_milli() const;
};

// At 95% of the cap the rate is forced to the floor and sinks are discounted
// 10% until supply falls back below the mark.
inline constexpr double kNearCapShare = 0.95;

RateQuote compute_rate(const RateInputs& inputs);

// The weekly constant published in-game and stored in D1, carrying every
// input so the number can be audited after the fact.
std::string audit_json(const RateQuote& quote, std::string_view iso_week);

}  // namespace poko::economy
