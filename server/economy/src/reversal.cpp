// MOD-08 / ECO-02: the balanced reversal transaction behind an overturn.
#include "poko/economy/reversal.hpp"

#include <string>

namespace poko::economy {

namespace {

bool starts_with(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         text.substr(0, prefix.size()) == prefix;
}

bool account_type_of(std::string_view account, AccountType& type) {
  if (starts_with(account, "player:")) {
    type = AccountType::player;
  } else if (starts_with(account, "developer:")) {
    type = AccountType::developer;
  } else if (starts_with(account, "system:")) {
    type = AccountType::system;
  } else if (account == "void") {
    type = AccountType::void_account;
  } else if (starts_with(account, "escrow:")) {
    type = AccountType::escrow;
  } else {
    return false;
  }
  return true;
}

}  // namespace

bool is_share_account(std::string_view account) {
  return starts_with(account, "asset:");
}

Transaction make_reversal(std::string_view case_id,
                          const std::vector<ReversalEntry>& entries,
                          std::uint64_t at) {
  Transaction tx;
  std::int64_t sum = 0;
  for (const ReversalEntry& entry : entries) {
    if (is_share_account(entry.account) || entry.amount == 0) continue;
    AccountType type = AccountType::player;
    // Failure yields an empty transaction, never a partial row list.
    if (!account_type_of(entry.account, type)) return {};
    tx.rows.push_back({entry.account, type, entry.amount});
    sum += entry.amount;
  }
  if (tx.rows.size() < 2 || sum != 0) return {};
  tx.tx_id = "reversal:" + std::string(case_id);
  tx.type = TxType::reversal;
  tx.idem_key = "reversal:" + std::string(case_id);
  tx.created_at = at;
  return tx;
}

}  // namespace poko::economy
