// EXC-02: bonding-curve pricing for game shares (spec 09).
// P(s) = 2 * (1 + s/4000)^2 Pokoins, rounded half-up to whole Pokoins.
// v1 is bonding curve only: buys walk up the curve, sells walk down it.
#pragma once

#include "poko/economy/sinks.hpp"

#include <cstdint>

namespace poko::economy {

inline constexpr std::int64_t kMaxSharesPerGame = 10'000;
inline constexpr std::int64_t kCurveScale = 4'000;

// Spot price at the current issued supply.
inline std::int64_t share_price(std::int64_t supply) {
  if (supply < 0 || supply > kMaxSharesPerGame) return 0;
  const std::int64_t base = kCurveScale + supply;
  const std::int64_t denominator = kCurveScale * kCurveScale;
  const std::int64_t numerator = 2 * base * base;
  return (numerator + denominator / 2) / denominator;
}

// Gross Pokoins for buying count shares from the current supply.
inline std::int64_t buy_cost(std::int64_t supply, std::int64_t count) {
  if (count <= 0 || supply < 0 || supply + count > kMaxSharesPerGame) {
    return 0;
  }
  std::int64_t total = 0;
  for (std::int64_t i = 0; i < count; ++i) {
    total += share_price(supply + i);
  }
  return total;
}

// Gross Pokoins for selling count shares back down the curve.
inline std::int64_t sell_proceeds(std::int64_t supply, std::int64_t count) {
  if (count <= 0 || supply <= 0 || count > supply) return 0;
  std::int64_t total = 0;
  for (std::int64_t i = 1; i <= count; ++i) {
    total += share_price(supply - i);
  }
  return total;
}

struct CurveQuote {
  std::int64_t gross = 0;  // curve price before tax
  std::int64_t tax = 0;    // 15% seller-side, zero on a buy
  std::int64_t net = 0;    // paid by a buyer, received by a seller
  bool valid = false;
};

inline CurveQuote quote_buy(std::int64_t supply, std::int64_t count) {
  CurveQuote quote;
  const std::int64_t gross = buy_cost(supply, count);
  if (gross <= 0) return quote;
  quote.gross = gross;
  quote.net = gross;
  quote.valid = true;
  return quote;
}

inline CurveQuote quote_sell(std::int64_t supply, std::int64_t count) {
  CurveQuote quote;
  const std::int64_t gross = sell_proceeds(supply, count);
  if (gross <= 0) return quote;
  const TaxSplit split = split_tax(gross);
  quote.gross = gross;
  quote.tax = split.tax;
  quote.net = split.kept;
  quote.valid = true;
  return quote;
}

}  // namespace poko::economy
