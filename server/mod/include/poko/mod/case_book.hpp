// MOD-06: moderation case lifecycle (spec 10). Open -> Claimed -> Reviewing ->
// Voting -> Resolved -> Appealed -> Closed. A claim older than two hours
// returns the case to Open and leaves the claimant's key consumed; every
// transition appends to the immutable audit log. Vote policy (two distinct
// moderators) belongs to MOD-07.
#pragma once

#include "poko/mod/audit.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kCaseClaimTimeoutSeconds = 2 * 60 * 60;

enum class CaseStatus : std::uint8_t {
  open,
  claimed,
  reviewing,
  voting,
  resolved,
  appealed,
  closed,
};

std::string_view name(CaseStatus status);

enum class CaseError : std::uint8_t {
  none,
  empty_case,
  empty_game,
  empty_reports,
  empty_moderator,
  empty_key,
  duplicate_case,
  unknown_case,
  wrong_status,
  not_owner,
  insufficient_votes,
};

std::string_view name(CaseError error);
std::string_view studio_explanation(CaseError error);

struct ModCase {
  std::string case_id;
  std::string game_id;
  std::string session_id;
  std::vector<std::string> report_ids;
  std::vector<std::string> suspect_ids;
  std::vector<std::string> evidence_cids;
  std::vector<std::string> votes;
  CaseStatus status = CaseStatus::open;
  std::string claimed_by;
  std::string claim_key_hash;
  std::uint64_t created_at = 0;
  std::uint64_t claimed_at = 0;
  std::uint64_t resolved_at = 0;
};

class CaseBook {
 public:
  explicit CaseBook(ImmutableAuditLog& audit) : audit_(audit) {}

  CaseError open_case(std::string_view case_id,
                      std::vector<std::string> report_ids,
                      std::string_view game_id, std::uint64_t now);

  CaseError claim(std::string_view case_id, std::string_view moderator_id,
                  std::string_view key_hash, std::uint64_t now);

  CaseError start_review(std::string_view case_id, std::string_view moderator_id,
                         std::uint64_t now);

  CaseError start_vote(std::string_view case_id, std::string_view moderator_id,
                       std::uint64_t now);

  CaseError resolve(std::string_view case_id, std::string_view moderator_id,
                    std::vector<std::string> votes, std::uint64_t now);

  CaseError appeal(std::string_view case_id, std::string_view moderator_id,
                   std::uint64_t now);

  CaseError close(std::string_view case_id, std::string_view moderator_id,
                  std::uint64_t now);

  // Returns every claimed case whose two-hour claim has lapsed to Open.
  std::size_t tick(std::uint64_t now);

  [[nodiscard]] const ModCase* find(std::string_view case_id) const;
  [[nodiscard]] std::size_t size() const { return cases_.size(); }

 private:
  CaseError require_owner(const ModCase& target, std::string_view moderator_id) const;
  void record(const ModCase& target, std::string_view moderator_id,
              std::string_view action, std::uint64_t now);

  ImmutableAuditLog& audit_;
  std::unordered_map<std::string, ModCase> cases_;
};

}  // namespace poko::moderation
