// EXC-03: atomic dual-ledger orders (spec 09). A primary buy moves Pokoins
// to the developer/void and mints shares from the game float in one logical
// order: both ledgers post or neither survives. Anything that would orphan
// one side is refused up front, and a late rejection is compensated.
#pragma once

#include "poko/economy/ledger.hpp"
#include "poko/economy/shares.hpp"
#include "poko/economy/sinks.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace poko::economy {

enum class OrderError : std::uint8_t {
  none,
  invalid_order,
  insufficient_balance,
  supply_exhausted,
  duplicate,
  ledger_rejected,
};

std::string_view name(OrderError error);

struct BuyFill {
  std::int64_t shares = 0;
  std::int64_t gross = 0;  // paid by the buyer
  std::int64_t tax = 0;    // 15% to void
  std::int64_t net = 0;    // to the game's developer
};

class ShareExchange {
 public:
  ShareExchange(Ledger& pokoins, ShareLedger& shares)
      : pokoins_(pokoins), shares_(shares) {}

  // Primary issuance: the buyer pays the curve price, the developer keeps 85%
  // and void takes 15%, while the float mints the shares to the buyer.
  OrderError buy(std::string_view buyer, std::string_view game,
                 std::int64_t count, std::string_view order_id,
                 std::uint64_t at, BuyFill& fill);

 private:
  Ledger& pokoins_;
  ShareLedger& shares_;
};

}  // namespace poko::economy
