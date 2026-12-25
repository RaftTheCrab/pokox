// EXC-05: pro-rata dividend split with floor math.
#include "poko/economy/dividend.hpp"

#include <algorithm>
#include <string>

namespace poko::economy {

DividendPlan plan_dividend(std::int64_t pool,
                           const std::map<std::string, std::int64_t>& holdings,
                           std::int64_t issued) {
  DividendPlan plan;
  if (pool <= 0 || issued <= 0) return plan;
  plan.pool = pool;
  plan.issued = issued;
  for (const auto& [account, held] : holdings) {
    if (held <= 0) continue;
    const std::int64_t amount = pool * held / issued;
    if (amount <= 0) continue;
    plan.shares.push_back({account, amount});
    plan.distributed += amount;
  }
  plan.retained = pool - plan.distributed;
  return plan;
}

std::string dividend_pool_account(std::string_view game_id) {
  return "system:dividend:" + std::string(game_id);
}

bool post_dividend(Ledger& ledger, std::string_view game_id,
                   std::uint64_t week_start, const DividendPlan& plan) {
  if (plan.distributed <= 0 || plan.shares.empty()) return false;
  Transaction tx;
  tx.tx_id = "dividend:" + std::string(game_id) + ":" +
             std::to_string(week_start);
  tx.type = TxType::dividend;
  tx.idem_key = tx.tx_id;
  tx.created_at = week_start;
  tx.rows.push_back(
      {dividend_pool_account(game_id), AccountType::system, -plan.distributed});
  for (const DividendShare& share : plan.shares) {
    tx.rows.push_back({share.account, AccountType::player, share.amount});
  }
  return ledger.post(tx) == LedgerError::none;
}

}  // namespace poko::economy
