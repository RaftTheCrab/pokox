// GAME-08: Pokoins buy cosmetics only (plan 02). A cosmetic may never carry
// gameplay power, so a purchase of anything with a power bonus, or of a
// gameplay item, is refused before any Pokoins move.
//
// C1 (spec 09): every Pokoins movement is a balanced pair of ledger rows, so a
// purchase is an `asset_buy` transaction (buyer -price, developer +85%, void
// +15%) posted through the idempotent ledger rather than a debit against a
// free-standing counter. The player's balance is derived from the rows, and
// the order id is the idempotency key, so a retried purchase debits once.
#pragma once

#include "poko/economy/idempotency.hpp"
#include "poko/economy/ledger.hpp"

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
  // The developer credited with 85% of the price; the remaining 15% is the
  // ECO-04 tax and burns to void. A purchase without one cannot be balanced.
  std::string developer_id;
};

enum class PurchaseError : std::uint8_t {
  none,
  not_cosmetic,
  grants_power,
  bad_price,
  already_owned,
  insufficient_pokoins,
  missing_developer,
  missing_order,
  duplicate_order,
  post_failed,
};

std::string_view name(PurchaseError error);

// The player's Pokoins balance, derived from the ledger rows. There is no
// authoritative balance anywhere else.
[[nodiscard]] std::int64_t wallet_balance(const IdempotentLedger& ledger,
                                          std::string_view player_id);

struct PurchaseResult {
  PurchaseError error = PurchaseError::none;
  std::int64_t balance = 0;
  bool owned = false;

  [[nodiscard]] bool ok() const { return error == PurchaseError::none; }
};

// Posts a balanced asset_buy on a valid cosmetic purchase and reports the
// buyer's derived balance. Every refusal posts nothing and leaves the balance
// and ownership untouched.
[[nodiscard]] PurchaseResult buy_cosmetic(const ShopItem& item,
                                          IdempotentLedger& ledger,
                                          std::string_view buyer_id,
                                          std::string_view order_id,
                                          std::uint64_t at, bool already_owned);

}  // namespace poko::economy
