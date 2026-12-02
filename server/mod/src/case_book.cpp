// MOD-06: case lifecycle and claim timeout.
#include "poko/mod/case_book.hpp"

#include <array>
#include <unordered_set>
#include <utility>

namespace poko::moderation {
namespace {

constexpr std::uint64_t kClaimTimeout = kCaseClaimTimeoutSeconds;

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

std::string detail_for(std::string_view moderator_id, std::string_view key_hash) {
  std::string detail = "{\"moderator\":\"";
  detail.append(json_escape(moderator_id));
  detail.push_back('"');
  if (!key_hash.empty()) {
    detail.append(",\"keyHash\":\"");
    detail.append(json_escape(key_hash));
    detail.push_back('"');
  }
  detail.push_back('}');
  return detail;
}

}  // namespace

std::string_view name(CaseStatus status) {
  static constexpr std::array<std::string_view, 7> kNames{
      "open", "claimed", "reviewing", "voting", "resolved", "appealed", "closed",
  };
  const auto index = static_cast<std::size_t>(status);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view name(CaseError error) {
  static constexpr std::array<std::string_view, 11> kNames{
      "none",        "empty_case",   "empty_game",  "empty_reports",
      "empty_moderator", "empty_key", "duplicate_case", "unknown_case",
      "wrong_status", "not_owner", "insufficient_votes",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(CaseError error) {
  switch (error) {
    case CaseError::none:
      return {};
    case CaseError::empty_case:
      return "A case needs an id.";
    case CaseError::empty_game:
      return "A case must name the game it belongs to.";
    case CaseError::empty_reports:
      return "A case must reference at least one report.";
    case CaseError::empty_moderator:
      return "The action needs a moderator.";
    case CaseError::empty_key:
      return "A claim needs the key hash that paid for it.";
    case CaseError::duplicate_case:
      return "A case with that id already exists.";
    case CaseError::unknown_case:
      return "No such case.";
    case CaseError::wrong_status:
      return "The case is not in a state that allows this action.";
    case CaseError::not_owner:
      return "Only the moderator who claimed the case may act on it.";
    case CaseError::insufficient_votes:
      return "Two distinct moderators must vote before the case can be resolved.";
  }
  return {"Unrecognised case error."};
}

CaseError CaseBook::open_case(std::string_view case_id,
                              std::vector<std::string> report_ids,
                              std::string_view game_id, std::uint64_t now) {
  if (case_id.empty()) return CaseError::empty_case;
  if (game_id.empty()) return CaseError::empty_game;
  if (report_ids.empty()) return CaseError::empty_reports;
  if (cases_.find(std::string(case_id)) != cases_.end()) {
    return CaseError::duplicate_case;
  }

  ModCase created;
  created.case_id = std::string(case_id);
  created.game_id = std::string(game_id);
  created.report_ids = std::move(report_ids);
  created.created_at = now;
  cases_.emplace(created.case_id, created);
  record(created, "detector", "case.open", now);
  return CaseError::none;
}

CaseError CaseBook::require_owner(const ModCase& target,
                                  std::string_view moderator_id) const {
  if (moderator_id.empty()) return CaseError::empty_moderator;
  if (target.claimed_by != moderator_id) return CaseError::not_owner;
  return CaseError::none;
}

void CaseBook::record(const ModCase& target, std::string_view moderator_id,
                      std::string_view action, std::uint64_t now) {
  audit_.append(moderator_id, action, target.case_id,
                detail_for(moderator_id, target.claim_key_hash), now);
}

CaseError CaseBook::claim(std::string_view case_id, std::string_view moderator_id,
                          std::string_view key_hash, std::uint64_t now) {
  if (moderator_id.empty()) return CaseError::empty_moderator;
  if (key_hash.empty()) return CaseError::empty_key;
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (target.status != CaseStatus::open) return CaseError::wrong_status;

  target.status = CaseStatus::claimed;
  target.claimed_by = std::string(moderator_id);
  target.claim_key_hash = std::string(key_hash);
  target.claimed_at = now;
  record(target, moderator_id, "case.claim", now);
  return CaseError::none;
}

CaseError CaseBook::start_review(std::string_view case_id,
                                 std::string_view moderator_id, std::uint64_t now) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (const CaseError owner = require_owner(target, moderator_id);
      owner != CaseError::none) {
    return owner;
  }
  if (target.status != CaseStatus::claimed) return CaseError::wrong_status;
  target.status = CaseStatus::reviewing;
  record(target, moderator_id, "case.review", now);
  return CaseError::none;
}

CaseError CaseBook::start_vote(std::string_view case_id,
                               std::string_view moderator_id, std::uint64_t now) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (const CaseError owner = require_owner(target, moderator_id);
      owner != CaseError::none) {
    return owner;
  }
  if (target.status != CaseStatus::reviewing) return CaseError::wrong_status;
  target.status = CaseStatus::voting;
  record(target, moderator_id, "case.vote", now);
  return CaseError::none;
}

CaseError CaseBook::resolve(std::string_view case_id,
                            std::string_view moderator_id,
                            std::vector<std::string> votes, std::uint64_t now) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (const CaseError owner = require_owner(target, moderator_id);
      owner != CaseError::none) {
    return owner;
  }
  if (target.status != CaseStatus::voting) return CaseError::wrong_status;
  std::unordered_set<std::string> voters;
  for (const std::string& vote : votes) {
    if (!vote.empty()) voters.insert(vote);
  }
  if (voters.size() < 2) return CaseError::insufficient_votes;
  target.status = CaseStatus::resolved;
  target.resolved_at = now;
  target.votes = std::move(votes);
  record(target, moderator_id, "case.resolve", now);
  return CaseError::none;
}

CaseError CaseBook::appeal(std::string_view case_id, std::string_view moderator_id,
                           std::uint64_t now) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (target.status != CaseStatus::resolved) return CaseError::wrong_status;
  if (moderator_id.empty()) return CaseError::empty_moderator;
  target.status = CaseStatus::appealed;
  record(target, moderator_id, "case.appeal", now);
  return CaseError::none;
}

CaseError CaseBook::close(std::string_view case_id, std::string_view moderator_id,
                          std::uint64_t now) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return CaseError::unknown_case;
  ModCase& target = found->second;
  if (target.status != CaseStatus::resolved &&
      target.status != CaseStatus::appealed) {
    return CaseError::wrong_status;
  }
  if (moderator_id.empty()) return CaseError::empty_moderator;
  target.status = CaseStatus::closed;
  record(target, moderator_id, "case.close", now);
  return CaseError::none;
}

std::size_t CaseBook::tick(std::uint64_t now) {
  std::size_t timed_out = 0;
  for (auto& [id, target] : cases_) {
    const bool claimable = target.status == CaseStatus::claimed ||
                           target.status == CaseStatus::reviewing;
    if (!claimable || now < target.claimed_at) continue;
    if (now - target.claimed_at < kClaimTimeout) continue;
    target.status = CaseStatus::open;
    target.claimed_by.clear();
    target.claim_key_hash.clear();
    target.claimed_at = 0;
    record(target, "system", "case.timeout", now);
    ++timed_out;
  }
  return timed_out;
}

const ModCase* CaseBook::find(std::string_view case_id) const {
  const auto found = cases_.find(std::string(case_id));
  return found == cases_.end() ? nullptr : &found->second;
}

}  // namespace poko::moderation
