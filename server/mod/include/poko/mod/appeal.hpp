// MOD-08: appeals and balanced ledger reversal (spec 10). A resolved case can
// be appealed within thirty days; the appeal reopens to a moderator who did
// not vote and is paid with a key the original claim did not use. Overturning
// takes two distinct votes that are not original voters, lifts bans and lands
// one balanced reversal transaction: Pokoins return from void through
// system:treasury.
#pragma once

#include "poko/mod/case_book.hpp"
#include "poko/economy/ledger.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kAppealWindowSeconds = 30 * 24 * 60 * 60;
inline constexpr std::string_view kTreasuryAccount = "system:treasury";

enum class AppealError : std::uint8_t {
  none,
  unknown_case,
  unknown_appeal,
  wrong_status,
  window_expired,
  empty_player,
  empty_reason,
  empty_moderator,
  empty_key,
  voter_conflict,
  reused_key,
  already_assigned,
  already_appealed,
  already_decided,
  insufficient_votes,
  unbalanced_reversal,
  reversal_rejected,
};

std::string_view name(AppealError error);
std::string_view studio_explanation(AppealError error);

struct LedgerEntry {
  std::string account;  // "player:<id>", "asset:<cid>" or "system:treasury"
  std::int64_t amount = 0;  // Pokoins or asset units
};

struct ReversalPlan {
  std::string case_id;
  std::vector<std::string> lifted_bans;
  std::vector<LedgerEntry> entries;

  [[nodiscard]] std::int64_t total() const;
  [[nodiscard]] bool balanced() const;
};

struct AppealRecord {
  std::string case_id;
  std::string player_id;
  std::string reason_code;
  std::string assigned_to;
  std::string key_hash;
  std::vector<std::string> votes;
  bool overturned = false;
  bool decided = false;
  ReversalPlan reversal;
  std::uint64_t filed_at = 0;
  std::uint64_t decided_at = 0;
};

class AppealBook {
 public:
  AppealBook(CaseBook& cases, ImmutableAuditLog& audit,
             economy::Ledger* ledger = nullptr)
      : cases_(cases), audit_(audit), ledger_(ledger) {}

  // Files an appeal on a resolved case within thirty days and reopens it.
  AppealError file(std::string_view case_id, std::string_view player_id,
                   std::string_view reason_code, std::uint64_t now);

  // Assigns a moderator who did not vote, with a key hash the original claim
  // did not use.
  AppealError assign(std::string_view case_id, std::string_view moderator_id,
                     std::string_view key_hash, std::uint64_t now);

  // Two distinct non-voter votes overturn the action; the reversal must be
  // balanced and lands with the listed bans lifted.
  AppealError overturn(std::string_view case_id,
                       std::vector<std::string> votes,
                       std::vector<std::string> lifted_bans,
                       std::vector<LedgerEntry> entries, std::uint64_t now);

  // Upholds the original action and closes the case.
  AppealError uphold(std::string_view case_id, std::uint64_t now);

  [[nodiscard]] const AppealRecord* find(std::string_view case_id) const;

 private:
  void record(const AppealRecord& appeal, std::string_view action,
              std::uint64_t now);

  CaseBook& cases_;
  ImmutableAuditLog& audit_;
  economy::Ledger* ledger_ = nullptr;
  std::unordered_map<std::string, AppealRecord> appeals_;
};

}  // namespace poko::moderation
