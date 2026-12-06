// GAME-08: Pokoins buy cosmetics only (plan 02). A cosmetic may never carry
// gameplay power, so a purchase of anything with a power bonus, or of a
// gameplay item, is refused before any Pokoins move.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace poko::economy {

inline constexpr std::int64_t kMaxCosmeticPower = 0;

enum class ItemKind : std::uint8_t { cosmetic, gameplay };

struct ShopItem {
  std::string id;
  ItemKind kind = ItemKind::gameplay;
  std::int64_t price_pokoins = 0;
  std::int64_t power_bonus = 0;
};

enum class PurchaseError : std::uint8_t {
  none,
  not_cosmetic,
  grants_power,
  bad_price,
  already_owned,
  insufficient_pokoins,
};

std::string_view name(PurchaseError error);

struct Wallet {
  std::int64_t pokoins = 0;
};

struct PurchaseResult {
  PurchaseError error = PurchaseError::none;
  std::int64_t balance = 0;
  bool owned = false;

  [[nodiscard]] bool ok() const { return error == PurchaseError::none; }
};

// Debits the wallet only on a valid cosmetic purchase. Every refusal leaves
// the balance and ownership untouched.
[[nodiscard]] PurchaseResult buy_cosmetic(const ShopItem& item, Wallet& wallet,
                                          bool already_owned);

}  // namespace poko::economy
