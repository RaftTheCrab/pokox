// EXC-05: weekly dividends from a game's 15% tax pool (spec 09, FIX F1).
// The pool is split pro-rata by held shares with floor math; the rounding
// remainder stays in the pool, never in a holder's balance.
#pragma once

#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy {

struct DividendShare {
  std::string account;  // "player:p-1"
  std::int64_t amount = 0;
};

struct DividendPlan {
  std::int64_t pool = 0;
  std::int64_t issued = 0;
  std::int64_t distributed = 0;
  std::int64_t retained = 0;  // rounding remainder left in the pool
  std::vector<DividendShare> shares;
};

// `holdings` maps player account names to share counts; `issued` is the
// game's total issued supply. The plan only ever distributes whole Pokoins
// up to the pool.
DividendPlan plan_dividend(std::int64_t pool,
                           const std::map<std::string, std::int64_t>& holdings,
                           std::int64_t issued);

// The pool account for a game ("system:dividend:<game>").
std::string dividend_pool_account(std::string_view game_id);

// Posts the plan as one balanced transaction from the pool to each holder.
// Returns false when the plan is empty or the ledger refuses it.
bool post_dividend(Ledger& ledger, std::string_view game_id,
                   std::uint64_t week_start, const DividendPlan& plan);

}  // namespace poko::economy
