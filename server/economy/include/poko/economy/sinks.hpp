// ECO-04: sinks and the void account (spec 09). The 15% seller-side tax, rent
// and burns all credit `void`, so destroyed Pokoins stay on the ledger and
// conservation remains provable.
#pragma once

#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <string_view>

namespace poko::economy {

inline constexpr std::int64_t kTaxPercent = 15;

struct TaxSplit {
  std::int64_t kept = 0;
  std::int64_t tax = 0;
};

// 85% stays with the seller/developer, the rest goes to void. The tax takes
// the rounding remainder so kept + tax always equals the price.
TaxSplit split_tax(std::int64_t price);

// asset_buy: buyer pays the full price, developer keeps 85%, void takes 15%.
Transaction make_asset_buy(std::string_view buyer, std::string_view developer,
                           std::int64_t price, std::string_view order_id,
                           std::uint64_t at);

// share_sell: buyer pays, seller keeps 85%, void takes 15%.
Transaction make_share_sell(std::string_view seller, std::string_view buyer,
                            std::int64_t price, std::string_view order_id,
                            std::uint64_t at);

// server_rent: the whole rent is burned to void.
Transaction make_server_rent(std::string_view payer, std::int64_t amount,
                             std::string_view rental_id, std::string_view period,
                             std::uint64_t at);

// Delisting refund: last price minus the 15% tax, paid from the treasury.
Transaction make_share_refund(std::string_view holder, std::int64_t last_price,
                              std::string_view game_id, std::uint64_t at);

}  // namespace poko::economy
