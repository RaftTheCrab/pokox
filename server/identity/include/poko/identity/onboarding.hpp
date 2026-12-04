// COM-03: contributor onboarding ladder (spec 18). One ordered path from a
// verified account to Trusted: account, role, agreement, CLA, then accepted
// changes. Every rung refuses out of order, and the portal's DCO flag comes
// from ContributionGate::submit rather than being asserted by a caller, so a
// change only counts after the gate has verified the licence and sign-offs.
#ifndef POKO_IDENTITY_ONBOARDING_HPP
#define POKO_IDENTITY_ONBOARDING_HPP

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "poko/identity/cla_dco.hpp"
#include "poko/identity/contributor.hpp"

namespace poko::identity {

// The ladder rungs in order; a contributor is always at exactly one.
enum class OnboardingRung {
  unregistered,
  verified,
  role_declared,
  agreement_accepted,
  licensed,
  contributing,
  trusted,
  maintainer,
};

struct OnboardingStatus {
  OnboardingRung rung = OnboardingRung::unregistered;
  int accepted_changes = 0;
  // The one call that moves the contributor up a rung; empty at maintainer.
  std::string next_step;
};

// Composes the portal (COM-01) with the CLA/DCO gate (COM-02). The ladder owns
// no state of its own: the rung is derived from the portal profile and the CLA
// registry, so two ladders over the same registries always agree.
class OnboardingLadder {
 public:
  OnboardingLadder(ContributorPortal& portal, ClaRegistry& cla)
      : portal_(portal), cla_(cla), gate_(cla) {}

  OnboardingStatus join(const std::string& user_id) {
    portal_.register_verified(user_id);
    return status(user_id);
  }

  OnboardingStatus declare_role(const std::string& user_id, ContributionRole role) {
    require_at_least(user_id, OnboardingRung::verified, "verify the account before the role");
    portal_.declare_role(user_id, role);
    return status(user_id);
  }

  OnboardingStatus accept_agreement(const std::string& user_id, std::uint32_t version) {
    require_at_least(user_id, OnboardingRung::role_declared,
                     "declare a role before the agreement");
    portal_.accept_agreement(user_id, version);
    return status(user_id);
  }

  // The CLA is a separate signature from the contributor agreement: a change
  // needs both, and the versions can bump independently.
  OnboardingStatus sign_cla(const std::string& user_id, std::uint32_t version) {
    require_at_least(user_id, OnboardingRung::agreement_accepted,
                     "accept the contributor agreement before the CLA");
    cla_.accept(user_id, version);
    return status(user_id);
  }

  // The rung that matters. A refused submission (unsigned commit, missing CLA,
  // thin review) throws and leaves the profile, the CLA and the gate counts
  // untouched; an accepted one hands the portal a DCO flag the gate derived.
  // The gate's tally is recorded only after the portal has accepted the change,
  // so a review or revocation refusal cannot leave a commit counted.
  int submit_change(const std::string& user_id, const std::vector<Commit>& commits,
                    const std::vector<std::string>& reviewers) {
    require_at_least(user_id, OnboardingRung::licensed, "sign the CLA before submitting a change");
    const SubmissionResult verified = gate_.verify(user_id, commits);
    if (!verified.accepted) throw std::runtime_error(verified.reason);
    ChangeSubmission submission;
    submission.author = user_id;
    submission.dco_signed = verified.accepted;
    submission.reviewers = reviewers;
    const int accepted = portal_.submit_change(user_id, submission);
    gate_.record(commits);
    return accepted;
  }

  OnboardingStatus nominate_maintainer(const std::string& user_id) {
    portal_.nominate_maintainer(user_id);
    return status(user_id);
  }

  OnboardingStatus offboard(const std::string& user_id) {
    portal_.offboard(user_id);
    return status(user_id);
  }

  OnboardingStatus status(const std::string& user_id) const {
    OnboardingStatus out;
    const auto profile = portal_.find(user_id);
    if (!profile) {
      out.next_step = "verify the account";
      return out;
    }
    out.accepted_changes = profile->accepted_changes;
    if (profile->trust == ContributorTrust::maintainer) {
      out.rung = OnboardingRung::maintainer;
    } else if (profile->trust == ContributorTrust::trusted) {
      out.rung = OnboardingRung::trusted;
    } else if (!profile->role_declared()) {
      out.rung = OnboardingRung::verified;
    } else if (!profile->agreement_current()) {
      out.rung = OnboardingRung::role_declared;
    } else if (!cla_.current(user_id)) {
      out.rung = OnboardingRung::agreement_accepted;
    } else if (profile->accepted_changes == 0) {
      out.rung = OnboardingRung::licensed;
    } else {
      out.rung = OnboardingRung::contributing;
    }
    out.next_step = next_step_for(out.rung, out.accepted_changes);
    // A revoked profile keeps its badges but can do nothing, so naming the next
    // rung would send a contributor to a call that throws.
    if (profile->access_revoked) out.next_step = "access is revoked";
    return out;
  }

  // The gate's own tally of accepted commits, kept apart from the portal's
  // contributor-facing count so the two can be compared.
  std::size_t accepted_commits() const { return gate_.accepted_commits(); }

 private:
  // Trusted stays on "submit a reviewed change" until the twenty accepted
  // changes that make a maintainer nomination possible.
  static const char* next_step_for(OnboardingRung rung, int accepted_changes) {
    switch (rung) {
      case OnboardingRung::unregistered: return "verify the account";
      case OnboardingRung::verified: return "declare a role";
      case OnboardingRung::role_declared: return "accept the contributor agreement";
      case OnboardingRung::agreement_accepted: return "sign the CLA";
      case OnboardingRung::licensed:
      case OnboardingRung::contributing: return "submit a reviewed change";
      case OnboardingRung::trusted:
        return accepted_changes < kMaintainerAfterAcceptedChanges ? "submit a reviewed change"
                                                                  : "nominate a maintainer";
      case OnboardingRung::maintainer: return "";
    }
    return "";
  }

  void require_at_least(const std::string& user_id, OnboardingRung required,
                        const char* reason) const {
    const auto rung = status(user_id).rung;
    if (static_cast<int>(rung) < static_cast<int>(required)) throw std::runtime_error(reason);
  }

  ContributorPortal& portal_;
  ClaRegistry& cla_;
  ContributionGate gate_;
};

}  // namespace poko::identity

#endif  // POKO_IDENTITY_ONBOARDING_HPP
