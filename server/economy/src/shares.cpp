// EXC-01: append-only share ledger, conserved per game.
#include "poko/economy/shares.hpp"

#include <unordered_set>

namespace poko::economy {

std::string_view name(ShareError error) {
  switch (error) {
    case ShareError::none:
      return "none";
    case ShareError::missing_tx_id:
      return "missing_tx_id";
    case ShareError::missing_game:
      return "missing_game";
    case ShareError::too_few_rows:
      return "too_few_rows";
    case ShareError::duplicate_account:
      return "duplicate_account";
    case ShareError::unbalanced:
      return "unbalanced";
    case ShareError::duplicate_tx:
      return "duplicate_tx";
  }
  return "unknown";
}

std::string_view studio_explanation(ShareError error) {
  switch (error) {
    case ShareError::none:
      return "The share transaction is valid.";
    case ShareError::missing_tx_id:
      return "A share transaction needs an id.";
    case ShareError::missing_game:
      return "A share transaction belongs to one game.";
    case ShareError::too_few_rows:
      return "A share transaction needs at least two rows.";
    case ShareError::duplicate_account:
      return "One account appears twice in the same transaction.";
    case ShareError::unbalanced:
      return "The share rows must sum to zero for the game.";
    case ShareError::duplicate_tx:
      return "That share transaction id already exists.";
  }
  return "Unknown share error.";
}

std::string float_account(std::string_view game_id) {
  return "game:" + std::string(game_id) + ":float";
}

ShareError ShareLedger::post(const ShareTransaction& tx) {
  if (tx.tx_id.empty()) return ShareError::missing_tx_id;
  if (tx.game_id.empty()) return ShareError::missing_game;
  if (tx.rows.size() < 2) return ShareError::too_few_rows;
  if (verify(tx.tx_id)) return ShareError::duplicate_tx;
  std::unordered_set<std::string> accounts;
  std::int64_t sum = 0;
  for (const ShareRow& row : tx.rows) {
    if (!accounts.insert(row.account).second) {
      return ShareError::duplicate_account;
    }
    sum += row.delta;
  }
  if (sum != 0) return ShareError::unbalanced;
  transactions_.push_back(tx);
  return ShareError::none;
}

std::int64_t ShareLedger::balance(std::string_view game_id,
                                  std::string_view account) const {
  std::int64_t total = 0;
  for (const ShareTransaction& tx : transactions_) {
    if (tx.game_id != game_id) continue;
    for (const ShareRow& row : tx.rows) {
      if (row.account == account) total += row.delta;
    }
  }
  return total;
}

std::int64_t ShareLedger::game_total(std::string_view game_id) const {
  std::int64_t total = 0;
  for (const ShareTransaction& tx : transactions_) {
    if (tx.game_id != game_id) continue;
    for (const ShareRow& row : tx.rows) total += row.delta;
  }
  return total;
}

bool ShareLedger::verify(std::string_view tx_id) const {
  for (const ShareTransaction& tx : transactions_) {
    if (tx.tx_id != tx_id) continue;
    std::int64_t sum = 0;
    for (const ShareRow& row : tx.rows) sum += row.delta;
    return sum == 0;
  }
  return false;
}

ShareTransaction make_share_transfer(std::string_view game_id,
                                     std::string_view from,
                                     std::string_view to, std::int64_t count,
                                     std::int64_t price,
                                     std::string_view order_id,
                                     std::uint64_t at) {
  ShareTransaction tx;
  if (count <= 0) return tx;
  tx.tx_id = "share_transfer:" + std::string(order_id);
  tx.game_id = std::string(game_id);
  tx.idem_key = tx.tx_id;
  tx.price = price;
  tx.created_at = at;
  tx.rows = {{std::string(from), -count}, {std::string(to), count}};
  return tx;
}

ShareTransaction make_share_mint(std::string_view game_id,
                                 std::string_view to, std::int64_t count,
                                 std::int64_t price, std::string_view order_id,
                                 std::uint64_t at) {
  ShareTransaction tx;
  if (count <= 0) return tx;
  tx.tx_id = "share_mint:" + std::string(order_id);
  tx.game_id = std::string(game_id);
  tx.idem_key = tx.tx_id;
  tx.price = price;
  tx.created_at = at;
  tx.rows = {{float_account(game_id), -count}, {std::string(to), count}};
  return tx;
}

}  // namespace poko::economy
