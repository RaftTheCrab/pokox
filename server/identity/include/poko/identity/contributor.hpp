// COM-01: contributor portal and roles (spec 18). A verified account declares
// one contribution role, accepts the current agreement version, and works in
// the sandbox until changes are accepted. Five accepted changes promote to
// Trusted; Maintainer needs a nomination at twenty or more. Rewards are
// reputation and badges only — never Pokoins, which would be a farmable
// faucet. Offboarding keeps badges and revokes access.
#ifndef POKO_IDENTITY_CONTRIBUTOR_HPP
#define POKO_IDENTITY_CONTRIBUTOR_HPP

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace poko::identity {

inline constexpr std::uint32_t kContributorAgreementVersion = 1;
inline constexpr int kTrustedAfterAcceptedChanges = 5;
inline constexpr int kMaintainerAfterAcceptedChanges = 20;
inline constexpr int kRequiredReviewers = 2;

enum class ContributionRole {
  none,
  code_contributor,
  asset_artist,
  translator,
  tester,
  moderator_volunteer,
  server_host,
  doc_writer,
  template_maker,
};

inline const char* role_name(ContributionRole role) {
  switch (role) {
    case ContributionRole::code_contributor: return "code_contributor";
    case ContributionRole::asset_artist: return "asset_artist";
    case ContributionRole::translator: return "translator";
    case ContributionRole::tester: return "tester";
    case ContributionRole::moderator_volunteer: return "moderator_volunteer";
    case ContributionRole::server_host: return "server_host";
    case ContributionRole::doc_writer: return "doc_writer";
    case ContributionRole::template_maker: return "template_maker";
    case ContributionRole::none: break;
  }
  return "none";
}

// Moderator volunteers get a separate elevation with a hidden identity; server
// hosts work under the donor agreement. Every other role is public.
struct RolePolicy {
  bool reputation_only = true;
  bool hidden_identity = false;
  bool needs_donor_agreement = false;
};

constexpr RolePolicy role_policy(ContributionRole role) {
  RolePolicy policy;
  if (role == ContributionRole::moderator_volunteer) policy.hidden_identity = true;
  if (role == ContributionRole::server_host) policy.needs_donor_agreement = true;
  return policy;
}

// Contribution never credits Pokoins (spec 18, "Rewards are reputation and
// visibility, never Pokoins"). The constant exists so tests and callers can
// assert the policy rather than infer it from a missing field.
inline constexpr bool kContributorAwardsPokoins = false;

// Distinct from account_record.hpp TrustLevel (sign-in tiers); this is
// the contribution ladder.
enum class ContributorTrust { verified, trusted, maintainer };

struct ContributorProfile {
  std::string user_id;
  ContributionRole role = ContributionRole::none;
  ContributorTrust trust = ContributorTrust::verified;
  std::optional<std::uint32_t> agreement_version;
  int accepted_changes = 0;
  bool maintainer_nominated = false;
  bool access_revoked = false;
  std::vector<std::string> badges;

  bool role_declared() const { return role != ContributionRole::none; }
  bool agreement_current() const {
    return agreement_version && *agreement_version == kContributorAgreementVersion;
  }
};

struct ChangeSubmission {
  std::string author;
  // Comes from ContributionGate::submit (cla_dco.hpp), never asserted by hand.
  bool dco_signed = false;
  std::vector<std::string> reviewers;
};

class ContributorPortal {
public:
  // Ladder step one: a verified account. The Worker verifies the account
  // (IDN rows) before this call; the portal only records eligibility.
  void register_verified(const std::string& user_id) {
    if (user_id.empty()) throw std::invalid_argument("user id is empty");
    std::lock_guard<std::mutex> lock(mutex_);
    if (profiles_.count(user_id) != 0) throw std::runtime_error("account already registered");
    ContributorProfile profile;
    profile.user_id = user_id;
    profiles_.emplace(user_id, std::move(profile));
  }

  // Ladder step two: declare one role. Re-declaring the same role is a no-op;
  // a different role is refused once a change has been accepted, so the
  // declared role matches the reviewed work.
  void declare_role(const std::string& user_id, ContributionRole role) {
    if (role == ContributionRole::none) throw std::invalid_argument("role is none");
    std::lock_guard<std::mutex> lock(mutex_);
    ContributorProfile& profile = must_find(user_id);
    if (profile.access_revoked) throw std::runtime_error("contributor access revoked");
    if (profile.role == role) return;
    if (profile.role_declared() && profile.accepted_changes > 0) {
      throw std::runtime_error("role locked after accepted changes");
    }
    profile.role = role;
  }

  // Ladder step three: accept the current agreement. A stale version is
  // refused, and a material change bumps the version so every contributor
  // must re-accept before the next change is accepted.
  void accept_agreement(const std::string& user_id, std::uint32_t version) {
    std::lock_guard<std::mutex> lock(mutex_);
    ContributorProfile& profile = must_find(user_id);
    if (profile.access_revoked) throw std::runtime_error("contributor access revoked");
    if (!profile.role_declared()) throw std::runtime_error("declare a role before the agreement");
    if (version != kContributorAgreementVersion) throw std::runtime_error("agreement version is not current");
    profile.agreement_version = version;
  }

  // A change is accepted only with the current agreement, a DCO sign-off, the
  // contributor named as its author, and two distinct reviewers who are not
  // the author. Refusals change nothing.
  // The fifth accepted change promotes to Trusted and awards the role badge.
  int submit_change(const std::string& user_id, const ChangeSubmission& submission) {
    std::lock_guard<std::mutex> lock(mutex_);
    ContributorProfile& profile = must_find(user_id);
    if (profile.access_revoked) throw std::runtime_error("contributor access revoked");
    if (!profile.role_declared()) throw std::runtime_error("declare a role first");
    if (!profile.agreement_current()) throw std::runtime_error("agreement is not current");
    if (!submission.dco_signed) throw std::runtime_error("dco sign-off missing");
    if (submission.author.empty() || submission.author != profile.user_id) {
      throw std::runtime_error("submission author does not match the contributor");
    }
    std::vector<std::string> distinct;
    for (const std::string& reviewer : submission.reviewers) {
      if (reviewer.empty()) throw std::runtime_error("reviewer id is empty");
      if (reviewer == profile.user_id) throw std::runtime_error("self-review is not allowed");
      bool seen = false;
      for (const std::string& kept : distinct) seen = seen || kept == reviewer;
      if (!seen) distinct.push_back(reviewer);
    }
    if (static_cast<int>(distinct.size()) < kRequiredReviewers) {
      throw std::runtime_error("two distinct reviewers required");
    }
    ++profile.accepted_changes;
    if (profile.badges.empty()) profile.badges.push_back(role_name(profile.role));
    if (profile.accepted_changes >= kTrustedAfterAcceptedChanges &&
        profile.trust == ContributorTrust::verified) {
      profile.trust = ContributorTrust::trusted;
    }
    return profile.accepted_changes;
  }

  // Trusted follows from accepted work; Maintainer additionally needs a
  // nomination and twenty accepted changes.
  void nominate_maintainer(const std::string& user_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    ContributorProfile& profile = must_find(user_id);
    if (profile.access_revoked) throw std::runtime_error("contributor access revoked");
    if (profile.trust != ContributorTrust::trusted) throw std::runtime_error("trusted level required");
    if (profile.accepted_changes < kMaintainerAfterAcceptedChanges) {
      throw std::runtime_error("twenty accepted changes required");
    }
    profile.maintainer_nominated = true;
    profile.trust = ContributorTrust::maintainer;
  }

  // Offboarding keeps badges and the reputation earned, and revokes access:
  // the profile stays readable but no further change is accepted.
  void offboard(const std::string& user_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    must_find(user_id).access_revoked = true;
  }

  std::optional<ContributorProfile> find(const std::string& user_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = profiles_.find(user_id);
    if (it == profiles_.end()) return std::nullopt;
    return it->second;
  }

private:
  ContributorProfile& must_find(const std::string& user_id) {
    auto it = profiles_.find(user_id);
    if (it == profiles_.end()) throw std::runtime_error("unknown contributor account");
    return it->second;
  }

  mutable std::mutex mutex_;
  std::map<std::string, ContributorProfile> profiles_;
};

}  // namespace poko::identity

#endif
