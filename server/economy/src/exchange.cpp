// EXC-03: the atomic buy path across the Pokoins and share ledgers.
#include "poko/economy/exchange.hpp"
#include "poko/economy/curve.hpp"

#include <array>

namespace poko::economy {

std::string_view name(OrderError error) {
  static constexpr std::array<std::string_view, 6> kNames{
      "none", "invalid_order", "insufficient_balance", "supply_exhausted",
      "duplicate", "ledger_rejected"};
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : "unknown";
}

OrderError ShareExchange::buy(std::string_view buyer, std::string_view game,
                              std::int64_t count, std::string_view order_id,
                              std::uint64_t at, BuyFill& fill) {
  fill = {};
  if (count <= 0 || buyer.empty() || game.empty() || order_id.empty()) {
    return OrderError::invalid_order;
  }
  const std::string pokoin_tx = "exchange_buy:" + std::string(order_id);
  const std::string share_tx = "share_mint:" + std::string(order_id);
  if (pokoins_.verify(pokoin_tx) || shares_.verify(share_tx)) {
    return OrderError::duplicate;
  }

  const std::int64_t issued =
      -shares_.balance(game, float_account(game));
  const CurveQuote quote = quote_buy(issued, count);
  if (!quote.valid) return OrderError::supply_exhausted;
  const std::string buyer_account = account_name(player_account(std::string(buyer)));
  if (pokoins_.balance(buyer_account) < quote.net) {
    return OrderError::insufficient_balance;
  }

  const TaxSplit split = split_tax(quote.gross);
  Transaction payment;
  payment.tx_id = pokoin_tx;
  payment.type = TxType::asset_buy;
  payment.idem_key = pokoin_tx;
  payment.created_at = at;
  payment.rows = {
      {buyer_account, AccountType::player, -quote.gross},
      {account_name(developer_account(std::string(game))),
       AccountType::developer, split.kept},
      {account_name(void_account()), AccountType::void_account, split.tax},
  };
  if (pokoins_.post(payment) != LedgerError::none) {
    return OrderError::ledger_rejected;
  }

  const ShareTransaction mint =
      make_share_mint(game, buyer_account, count, quote.gross, order_id, at);
  if (shares_.post(mint) != ShareError::none) {
    // Roll the money back with a mirrored transaction so no Pokoins are
    // orphaned by a failed mint.
    Transaction rollback = payment;
    rollback.tx_id = pokoin_tx + ":rollback";
    rollback.idem_key = rollback.tx_id;
    for (LedgerRow& row : rollback.rows) row.delta = -row.delta;
    pokoins_.post(rollback);
    return OrderError::ledger_rejected;
  }

  fill.shares = count;
  fill.gross = quote.gross;
  fill.tax = split.tax;
  fill.net = split.kept;
  return OrderError::none;
}

}  // namespace poko::economy
