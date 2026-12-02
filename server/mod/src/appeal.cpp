// MOD-08: appeal window, non-voter assignment, two-vote overturn and the
// balanced reversal transaction.
#include "poko/mod/appeal.hpp"
#include "poko/economy/reversal.hpp"

#include <array>
#include <unordered_set>
#include <utility>

namespace poko::moderation {

namespace {

std::string json_escape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char raw : text) {
    switch (raw) {
      case '"':
        out.append("\\\"");
        break;
      case '\\':
        out.append("\\\\");
        break;
      default:
        out.push_back(raw);
    }
  }
  return out;
}

std::string reason_detail(std::string_view reason_code) {
  std::string detail = "{\"reason\":\"";
  detail.append(json_escape(reason_code));
  detail.append("\"}");
  return detail;
}

bool voted_on_case(const ModCase& target, std::string_view moderator_id) {
  for (const std::string& vote : target.votes) {
    if (vote == moderator_id) return true;
  }
  return false;
}

}  // namespace

std::string_view name(AppealError error) {
  static constexpr std::array<std::string_view, 17> kNames{
      "none",          "unknown_case",     "unknown_appeal",
      "wrong_status",  "window_expired",   "empty_player",
      "empty_reason",  "empty_moderator",  "empty_key",
      "voter_conflict", "reused_key",      "already_assigned",
      "already_appealed", "already_decided", "insufficient_votes",
      "unbalanced_reversal", "reversal_rejected",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(AppealError error) {
  switch (error) {
    case AppealError::none:
      return {};
    case AppealError::unknown_case:
      return "No such case.";
    case AppealError::unknown_appeal:
      return "No appeal has been filed for that case.";
    case AppealError::wrong_status:
      return "The case is not in a state that allows this action.";
    case AppealError::window_expired:
      return "The thirty-day appeal window has passed.";
    case AppealError::empty_player:
      return "An appeal needs the player who filed it.";
    case AppealError::empty_reason:
      return "An appeal needs a reason code.";
    case AppealError::empty_moderator:
      return "The appeal needs a moderator.";
    case AppealError::empty_key:
      return "The appeal needs the key hash that pays for it.";
    case AppealError::voter_conflict:
      return "A moderator who voted on the case cannot handle its appeal.";
    case AppealError::reused_key:
      return "The appeal needs a fresh key; the claim key is consumed.";
    case AppealError::already_assigned:
      return "The appeal already has a moderator.";
    case AppealError::already_appealed:
      return "An appeal is already on file for that case.";
    case AppealError::already_decided:
      return "The appeal has already been decided.";
    case AppealError::insufficient_votes:
      return "Two distinct moderators who did not vote must overturn.";
    case AppealError::unbalanced_reversal:
      return "The reversal must be one balanced transaction.";
    case AppealError::reversal_rejected:
      return "The ledger refused the reversal transaction.";
  }
  return {"Unrecognised appeal error."};
}

std::int64_t ReversalPlan::total() const {
  std::int64_t sum = 0;
  for (const LedgerEntry& entry : entries) sum += entry.amount;
  return sum;
}

bool ReversalPlan::balanced() const {
  return entries.size() >= 2 && total() == 0;
}

void AppealBook::record(const AppealRecord& appeal, std::string_view action,
                        std::uint64_t now) {
  audit_.append("system", action, appeal.case_id,
                reason_detail(appeal.reason_code), now);
}

AppealError AppealBook::file(std::string_view case_id,
                             std::string_view player_id,
                             std::string_view reason_code,
                             std::uint64_t now) {
  const ModCase* target = cases_.find(case_id);
  if (target == nullptr) return AppealError::unknown_case;
  if (appeals_.find(std::string(case_id)) != appeals_.end()) {
    return AppealError::already_appealed;
  }
  if (target->status != CaseStatus::resolved) return AppealError::wrong_status;
  if (player_id.empty()) return AppealError::empty_player;
  if (reason_code.empty()) return AppealError::empty_reason;
  if (target->resolved_at == 0 || now < target->resolved_at) {
    return AppealError::window_expired;
  }
  if (now - target->resolved_at > kAppealWindowSeconds) {
    return AppealError::window_expired;
  }

  if (cases_.appeal(case_id, player_id, now) != CaseError::none) {
    return AppealError::wrong_status;
  }
  AppealRecord filed;
  filed.case_id = std::string(case_id);
  filed.player_id = std::string(player_id);
  filed.reason_code = std::string(reason_code);
  filed.filed_at = now;
  const std::string case_key = filed.case_id;
  appeals_.emplace(case_key, std::move(filed));
  return AppealError::none;
}

AppealError AppealBook::assign(std::string_view case_id,
                               std::string_view moderator_id,
                               std::string_view key_hash, std::uint64_t now) {
  const auto found = appeals_.find(std::string(case_id));
  if (found == appeals_.end()) return AppealError::unknown_appeal;
  AppealRecord& appeal = found->second;
  if (appeal.decided) return AppealError::already_decided;
  if (moderator_id.empty()) return AppealError::empty_moderator;
  if (key_hash.empty()) return AppealError::empty_key;
  const ModCase* target = cases_.find(case_id);
  if (target == nullptr) return AppealError::unknown_case;
  if (voted_on_case(*target, moderator_id)) return AppealError::voter_conflict;
  if (!target->claim_key_hash.empty() && target->claim_key_hash == key_hash) {
    return AppealError::reused_key;
  }
  if (!appeal.assigned_to.empty()) return AppealError::already_assigned;

  appeal.assigned_to = std::string(moderator_id);
  appeal.key_hash = std::string(key_hash);
  audit_.append(moderator_id, "appeal.assign", appeal.case_id,
                reason_detail(appeal.reason_code), now);
  return AppealError::none;
}

AppealError AppealBook::overturn(std::string_view case_id,
                                 std::vector<std::string> votes,
                                 std::vector<std::string> lifted_bans,
                                 std::vector<LedgerEntry> entries,
                                 std::uint64_t now) {
  const auto found = appeals_.find(std::string(case_id));
  if (found == appeals_.end()) return AppealError::unknown_appeal;
  AppealRecord& appeal = found->second;
  if (appeal.decided) return AppealError::already_decided;
  const ModCase* target = cases_.find(case_id);
  if (target == nullptr) return AppealError::unknown_case;
  if (target->status != CaseStatus::appealed) return AppealError::wrong_status;

  std::unordered_set<std::string> voters;
  for (const std::string& vote : votes) {
    if (!vote.empty()) voters.insert(vote);
  }
  if (voters.size() < 2) return AppealError::insufficient_votes;
  for (const std::string& vote : voters) {
    if (voted_on_case(*target, vote)) return AppealError::voter_conflict;
  }
  ReversalPlan plan;
  plan.case_id = std::string(case_id);
  plan.lifted_bans = std::move(lifted_bans);
  plan.entries = std::move(entries);
  if (!plan.balanced()) return AppealError::unbalanced_reversal;

  if (ledger_ != nullptr) {
    std::vector<economy::ReversalEntry> pokoins;
    std::int64_t sum = 0;
    for (const LedgerEntry& entry : plan.entries) {
      if (economy::is_share_account(entry.account)) continue;
      pokoins.push_back({entry.account, entry.amount});
      sum += entry.amount;
    }
    if (pokoins.size() < 2 || sum != 0) {
      return AppealError::unbalanced_reversal;
    }
    const economy::Transaction tx =
        economy::make_reversal(plan.case_id, pokoins, now);
    if (ledger_->post(tx) != economy::LedgerError::none) {
      return AppealError::reversal_rejected;
    }
  }

  if (cases_.close(case_id, votes.front(), now) != CaseError::none) {
    return AppealError::wrong_status;
  }
  appeal.votes = votes;
  appeal.overturned = true;
  appeal.decided = true;
  appeal.decided_at = now;
  appeal.reversal = std::move(plan);
  audit_.append(votes.front(), "appeal.overturn", appeal.case_id,
                reason_detail(appeal.reason_code), now);
  return AppealError::none;
}

AppealError AppealBook::uphold(std::string_view case_id, std::uint64_t now) {
  const auto found = appeals_.find(std::string(case_id));
  if (found == appeals_.end()) return AppealError::unknown_appeal;
  AppealRecord& appeal = found->second;
  if (appeal.decided) return AppealError::already_decided;
  const ModCase* target = cases_.find(case_id);
  if (target == nullptr) return AppealError::unknown_case;
  if (target->status != CaseStatus::appealed) return AppealError::wrong_status;

  appeal.decided = true;
  appeal.decided_at = now;
  if (cases_.close(case_id, "system", now) != CaseError::none) {
    return AppealError::wrong_status;
  }
  record(appeal, "appeal.uphold", now);
  return AppealError::none;
}

const AppealRecord* AppealBook::find(std::string_view case_id) const {
  const auto found = appeals_.find(std::string(case_id));
  return found == appeals_.end() ? nullptr : &found->second;
}

}  // namespace poko::moderation
