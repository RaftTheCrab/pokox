// EXC-04: circuit breaker and position caps (spec 09). Secondary trades may
// not move more than +/-10% against the price 24 hours earlier, and no holder
// may exceed 5% of a game's issued shares.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>

namespace poko::economy {

inline constexpr std::int64_t kBreakerPercent = 10;
inline constexpr std::int64_t kPositionCapPercent = 5;
inline constexpr std::uint64_t kBreakerWindow = 24 * 60 * 60;

enum class TradeError : std::uint8_t {
  none,
  bad_price,
  breaker_tripped,
  position_cap,
};

std::string_view name(TradeError error);

class MarketGuard {
 public:
  // Reference price for the breaker: the oldest observed trade still inside
  // the 24-hour window, or 0 when none is.
  [[nodiscard]] std::int64_t reference(std::string_view game,
                                       std::uint64_t now) const;

  // A trade is allowed when it stays within +/-10% of the reference. The
  // first trade of a window sets the reference and always passes.
  TradeError check_trade(std::string_view game, std::int64_t price,
                         std::uint64_t now) const;

  // Records a filled secondary trade.
  void observe(std::string_view game, std::int64_t price, std::uint64_t now);

  // True when holding `held + count` shares would exceed 5% of `issued`.
  [[nodiscard]] static bool exceeds_position(std::int64_t held,
                                             std::int64_t count,
                                             std::int64_t issued);

  // Smallest whole-share cap allowed for a game (5% of issued, floor).
  [[nodiscard]] static std::int64_t position_cap(std::int64_t issued);

 private:
  struct Trade {
    std::int64_t price = 0;
    std::uint64_t at = 0;
  };
  std::map<std::string, std::deque<Trade>> trades_;
};

}  // namespace poko::economy
