#include "poko/economy/cosmetics.hpp"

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
  }
  return "unknown";
}

PurchaseResult buy_cosmetic(const ShopItem& item, Wallet& wallet,
                            bool already_owned) {
  PurchaseResult result;
  result.balance = wallet.pokoins;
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
  if (wallet.pokoins < item.price_pokoins) {
    result.error = PurchaseError::insufficient_pokoins;
    return result;
  }
  wallet.pokoins -= item.price_pokoins;
  result.balance = wallet.pokoins;
  result.owned = true;
  return result;
}

}  // namespace poko::economy
