// GAME-08 / C1: a cosmetic purchase moves Pokoins only through the ledger.
#include "poko/economy/cosmetics.hpp"

#include "poko/economy/sinks.hpp"

#include <string>

namespace poko::economy {

std::string_view name(PurchaseError error) {
  switch (error) {
    case PurchaseError::none:
      return "none";
    case PurchaseError::not_cosmetic:
      return "not_cosmetic";
    case PurchaseError::grants_power:
      return "grants_power";
    case PurchaseError::bad_price:
      return "bad_price";
    case PurchaseError::already_owned:
      return "already_owned";
    case PurchaseError::insufficient_pokoins:
      return "insufficient_pokoins";
    case PurchaseError::missing_developer:
      return "missing_developer";
    case PurchaseError::missing_order:
      return "missing_order";
    case PurchaseError::duplicate_order:
      return "duplicate_order";
    case PurchaseError::post_failed:
      return "post_failed";
  }
  return "unknown";
}

std::int64_t wallet_balance(const IdempotentLedger& ledger,
                            std::string_view player_id) {
  return ledger.balance(account_name(player_account(std::string(player_id))));
}

PurchaseResult buy_cosmetic(const ShopItem& item, IdempotentLedger& ledger,
                            std::string_view buyer_id,
                            std::string_view order_id, std::uint64_t at,
                            bool already_owned) {
  PurchaseResult result;
  result.balance = wallet_balance(ledger, buyer_id);
  result.owned = already_owned;
  if (item.kind != ItemKind::cosmetic) {
    result.error = PurchaseError::not_cosmetic;
    return result;
  }
  // Any bonus, positive or negative, is gameplay power: a cosmetic that
  // debuffs is a gameplay item too.
  if (item.power_bonus != kMaxCosmeticPower) {
    result.error = PurchaseError::grants_power;
    return result;
  }
  if (item.price_pokoins <= 0) {
    result.error = PurchaseError::bad_price;
    return result;
  }
  if (already_owned) {
    result.error = PurchaseError::already_owned;
    return result;
  }
  // The 85% credit needs a named developer and the order id is the
  // idempotency key; without either the transaction cannot be built at all.
  if (item.developer_id.empty()) {
    result.error = PurchaseError::missing_developer;
    return result;
  }
  if (order_id.empty()) {
    result.error = PurchaseError::missing_order;
    return result;
  }
  if (result.balance < item.price_pokoins) {
    result.error = PurchaseError::insufficient_pokoins;
    return result;
  }
  const Transaction tx = make_asset_buy(buyer_id, item.developer_id,
                                        item.price_pokoins, order_id, at);
  const PostResult posted = ledger.post_once(tx);
  if (posted == PostResult::duplicate) {
    // The order already paid. Report the refusal rather than debiting twice.
    result.error = PurchaseError::duplicate_order;
    return result;
  }
  if (posted != PostResult::applied) {
    result.error = PurchaseError::post_failed;
    return result;
  }
  result.balance = wallet_balance(ledger, buyer_id);
  result.owned = true;
  return result;
}

}  // namespace poko::economy
