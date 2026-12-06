// EXC-04: the +/-10% / 24h breaker and the 5% position cap.
#include "poko/economy/market.hpp"

namespace poko::economy {

std::string_view name(TradeError error) {
  switch (error) {
    case TradeError::none:
      return "none";
    case TradeError::bad_price:
      return "bad_price";
    case TradeError::breaker_tripped:
      return "breaker_tripped";
    case TradeError::position_cap:
      return "position_cap";
  }
  return "unknown";
}

std::int64_t MarketGuard::reference(std::string_view game,
                                    std::uint64_t now) const {
  const auto found = trades_.find(std::string(game));
  if (found == trades_.end()) return 0;
  for (const Trade& trade : found->second) {
    if (now <= trade.at || now - trade.at <= kBreakerWindow) {
      return trade.price;
    }
  }
  return 0;
}

TradeError MarketGuard::check_trade(std::string_view game, std::int64_t price,
                                    std::uint64_t now) const {
  if (price <= 0) return TradeError::bad_price;
  const std::int64_t base = reference(game, now);
  if (base <= 0) return TradeError::none;
  const std::int64_t delta = price - base;
  const std::int64_t change = delta < 0 ? -delta : delta;
  if (change * 100 > base * kBreakerPercent) {
    return TradeError::breaker_tripped;
  }
  return TradeError::none;
}

void MarketGuard::observe(std::string_view game, std::int64_t price,
                          std::uint64_t now) {
  if (price <= 0) return;
  auto& window = trades_[std::string(game)];
  window.push_back({price, now});
  while (!window.empty() && now > window.front().at &&
         now - window.front().at > kBreakerWindow) {
    window.pop_front();
  }
}

std::int64_t MarketGuard::position_cap(std::int64_t issued) {
  if (issued <= 0) return 0;
  return issued * kPositionCapPercent / 100;
}

bool MarketGuard::exceeds_position(std::int64_t held, std::int64_t count,
                                   std::int64_t issued) {
  if (count <= 0) return false;
  return held + count > position_cap(issued);
}

}  // namespace poko::economy
