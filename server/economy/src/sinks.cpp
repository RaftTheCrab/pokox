// ECO-04: sink builders that send tax, rent and refund tax to void.
#include "poko/economy/sinks.hpp"

#include "poko/economy/idempotency.hpp"

#include <string>

namespace poko::economy {

TaxSplit split_tax(std::int64_t price) {
  if (price <= 0) return {};
  const std::int64_t kept = round_ratio(price, 100 - kTaxPercent, 100);
  return TaxSplit{kept, price - kept};
}

Transaction make_asset_buy(std::string_view buyer, std::string_view developer,
                           std::int64_t price, std::string_view order_id,
                           std::uint64_t at) {
  Transaction tx;
  if (price <= 0) return tx;
  const TaxSplit split = split_tax(price);
  tx.tx_id = "asset_buy:" + std::string(order_id);
  tx.type = TxType::asset_buy;
  tx.idem_key = asset_buy_key(order_id);
  tx.created_at = at;
  tx.rows = {
      {account_name(player_account(std::string(buyer))), AccountType::player,
       -price},
      {account_name(developer_account(std::string(developer))),
       AccountType::developer, split.kept},
      {account_name(void_account()), AccountType::void_account, split.tax},
  };
  return tx;
}

Transaction make_share_sell(std::string_view seller, std::string_view buyer,
                            std::int64_t price, std::string_view order_id,
                            std::uint64_t at) {
  Transaction tx;
  if (price <= 0) return tx;
  const TaxSplit split = split_tax(price);
  tx.tx_id = "share_sell:" + std::string(order_id);
  tx.type = TxType::share_sell;
  tx.created_at = at;
  tx.rows = {
      {account_name(player_account(std::string(buyer))), AccountType::player,
       -price},
      {account_name(player_account(std::string(seller))), AccountType::player,
       split.kept},
      {account_name(void_account()), AccountType::void_account, split.tax},
  };
  return tx;
}

Transaction make_server_rent(std::string_view payer, std::int64_t amount,
                             std::string_view rental_id, std::string_view period,
                             std::uint64_t at) {
  Transaction tx;
  if (amount <= 0) return tx;
  tx.tx_id = "rent:" + std::string(rental_id) + ":" + std::string(period);
  tx.type = TxType::server_rent;
  tx.idem_key = "server_rent:" + std::string(rental_id) + ":" +
                std::string(period);
  tx.created_at = at;
  tx.rows = {
      {account_name(player_account(std::string(payer))), AccountType::player,
       -amount},
      {account_name(void_account()), AccountType::void_account, amount},
  };
  return tx;
}

Transaction make_share_refund(std::string_view holder, std::int64_t last_price,
                              std::string_view game_id, std::uint64_t at) {
  Transaction tx;
  if (last_price <= 0) return tx;
  const TaxSplit split = split_tax(last_price);
  tx.tx_id = "share_refund:" + std::string(game_id) + ":" + std::string(holder);
  tx.type = TxType::share_refund;
  tx.created_at = at;
  tx.rows = {
      {account_name(system_account("treasury")), AccountType::system,
       -last_price},
      {account_name(player_account(std::string(holder))), AccountType::player,
       split.kept},
      {account_name(void_account()), AccountType::void_account, split.tax},
  };
  return tx;
}

}  // namespace poko::economy
