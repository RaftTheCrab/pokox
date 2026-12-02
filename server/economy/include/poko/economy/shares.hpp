// EXC-01: the share ledger (spec 09). Per game, share rows are append-only
// and balanced: shares move between holders, never appear or vanish, and the
// client never reports counts.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy {

enum class ShareError : std::uint8_t {
  none,
  missing_tx_id,
  missing_game,
  too_few_rows,
  duplicate_account,
  unbalanced,
  duplicate_tx,
};

std::string_view name(ShareError error);
std::string_view studio_explanation(ShareError error);

struct ShareRow {
  std::string account;  // "player:p-1", "game:g-1:float", "escrow:order-3"
  std::int64_t delta = 0;
};

struct ShareTransaction {
  std::string tx_id;
  std::string game_id;
  std::string idem_key;
  std::int64_t price = 0;  // Pokoins per share, for the audit trail
  std::uint64_t created_at = 0;
  std::vector<ShareRow> rows;
};

class ShareLedger {
 public:
  ShareError post(const ShareTransaction& tx);

  [[nodiscard]] std::int64_t balance(std::string_view game_id,
                                     std::string_view account) const;
  [[nodiscard]] std::int64_t game_total(std::string_view game_id) const;
  [[nodiscard]] bool verify(std::string_view tx_id) const;
  [[nodiscard]] std::size_t size() const { return transactions_.size(); }
  [[nodiscard]] const std::vector<ShareTransaction>& transactions() const {
    return transactions_;
  }

 private:
  std::vector<ShareTransaction> transactions_;
};

// The per-game float that issues shares; every mint pulls from it so the game
// stays conserved.
std::string float_account(std::string_view game_id);

// Transfers existing shares between two accounts of one game.
ShareTransaction make_share_transfer(std::string_view game_id,
                                     std::string_view from,
                                     std::string_view to, std::int64_t count,
                                     std::int64_t price,
                                     std::string_view order_id,
                                     std::uint64_t at);

// Issues new shares from the game float to a holder.
ShareTransaction make_share_mint(std::string_view game_id,
                                 std::string_view to, std::int64_t count,
                                 std::int64_t price, std::string_view order_id,
                                 std::uint64_t at);

}  // namespace poko::economy
