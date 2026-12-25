// EXC-03: the atomic buy path across the Pokoins and share ledgers.
#include "poko/economy/exchange.hpp"
#include "poko/economy/curve.hpp"

#include <limits>

namespace poko::economy {

std::string_view name(OrderError error) {
  switch (error) {
    case OrderError::none:
      return "none";
    case OrderError::invalid_order:
      return "invalid_order";
    case OrderError::insufficient_balance:
      return "insufficient_balance";
    case OrderError::supply_exhausted:
      return "supply_exhausted";
    case OrderError::duplicate:
      return "duplicate";
    case OrderError::ledger_rejected:
      return "ledger_rejected";
  }
  return "unknown";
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

namespace {

std::string listing_escrow_name(std::string_view listing_id) {
  return account_name(escrow_account(std::string(listing_id)));
}

}  // namespace

// GAME-09: secondary listing for Bakery shares. The seller's shares leave
// their account for escrow, so a listing can never be filled twice.
OrderError ShareExchange::list(std::string_view seller, std::string_view game,
                               std::int64_t count,
                               std::int64_t price_per_share,
                               std::string_view listing_id, std::uint64_t at) {
  if (count <= 0 || price_per_share <= 0 || seller.empty() || game.empty() ||
      listing_id.empty()) {
    return OrderError::invalid_order;
  }
  for (const Listing& listing : listings_) {
    if (listing.id == listing_id) return OrderError::duplicate;
  }
  const std::string seller_account =
      account_name(player_account(std::string(seller)));
  if (shares_.balance(game, seller_account) < count) {
    return OrderError::insufficient_balance;
  }
  const std::string tx_id = "share_escrow:" + std::string(listing_id);
  if (shares_.post(make_share_transfer(game, seller_account,
                                       listing_escrow_name(listing_id), count,
                                       price_per_share, tx_id, at)) !=
      ShareError::none) {
    return OrderError::ledger_rejected;
  }
  Listing listing;
  listing.id = std::string(listing_id);
  listing.seller = std::string(seller);
  listing.game = std::string(game);
  listing.shares = count;
  listing.price_per_share = price_per_share;
  listing.active = true;
  listings_.push_back(listing);
  return OrderError::none;
}

OrderError ShareExchange::fill(std::string_view listing_id,
                               std::string_view buyer, std::uint64_t at,
                               SellFill& fill) {
  fill = {};
  Listing* listing = nullptr;
  for (Listing& candidate : listings_) {
    if (candidate.id == listing_id) {
      listing = &candidate;
      break;
    }
  }
  if (listing == nullptr || !listing->active || buyer.empty()) {
    return OrderError::invalid_order;
  }
  const std::string buyer_account =
      account_name(player_account(std::string(buyer)));
  if (buyer_account == account_name(player_account(listing->seller))) {
    return OrderError::invalid_order;
  }
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  if (listing->price_per_share > kMax / listing->shares) {
    return OrderError::invalid_order;
  }
  const std::int64_t gross = listing->price_per_share * listing->shares;
  if (pokoins_.balance(buyer_account) < gross) {
    return OrderError::insufficient_balance;
  }
  const std::string order_id = "fill:" + listing->id;
  const Transaction payment = make_share_sell(
      listing->seller, std::string(buyer), gross, order_id, at);
  if (pokoins_.post(payment) != LedgerError::none) {
    return OrderError::ledger_rejected;
  }
  const std::string share_tx = "share_fill:" + listing->id;
  if (shares_.post(make_share_transfer(listing->game,
                                       listing_escrow_name(listing->id),
                                       buyer_account, listing->shares,
                                       listing->price_per_share, share_tx,
                                       at)) != ShareError::none) {
    Transaction rollback = payment;
    rollback.tx_id = payment.tx_id + ":rollback";
    rollback.idem_key = rollback.tx_id;
    for (LedgerRow& row : rollback.rows) row.delta = -row.delta;
    pokoins_.post(rollback);
    return OrderError::ledger_rejected;
  }
  listing->active = false;
  const TaxSplit split = split_tax(gross);
  fill.shares = listing->shares;
  fill.gross = gross;
  fill.tax = split.tax;
  fill.net = split.kept;
  return OrderError::none;
}

OrderError ShareExchange::cancel(std::string_view listing_id,
                                 std::uint64_t at) {
  for (Listing& listing : listings_) {
    if (listing.id != listing_id) continue;
    if (!listing.active) return OrderError::invalid_order;
    const std::string seller_account =
        account_name(player_account(listing.seller));
    if (shares_.post(make_share_transfer(listing.game,
                                         listing_escrow_name(listing.id),
                                         seller_account, listing.shares,
                                         listing.price_per_share,
                                         "share_cancel:" + listing.id,
                                         at)) != ShareError::none) {
      return OrderError::ledger_rejected;
    }
    listing.active = false;
    return OrderError::none;
  }
  return OrderError::invalid_order;
}

}  // namespace poko::economy
