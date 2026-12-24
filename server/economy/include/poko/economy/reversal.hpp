// MOD-08 / ECO-02: a moderator overturn posts one balanced reversal
// transaction, so balances return to what they were before the action.
#pragma once

#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy {

struct ReversalEntry {
  std::string account;  // "player:p-1", "system:treasury", "asset:cid-9"
  std::int64_t amount = 0;
};

// Asset rows ("asset:<cid>") are restitution for shares and are not part of
// the Pokoins transaction.
bool is_share_account(std::string_view account);

// Builds the reversal transaction keyed by the case. The non-share entries
// must sum to zero per currency; anything else yields an empty transaction
// that the ledger rejects.
Transaction make_reversal(std::string_view case_id,
                          const std::vector<ReversalEntry>& entries,
                          std::uint64_t at);

}  // namespace poko::economy
