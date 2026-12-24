// COM-02 acceptance: CLA versioned grant and DCO 1.1 Signed-off-by enforcement.
#include "poko/identity/cla_dco.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::identity;

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "COM-02 failed: " << message << '\n';
    std::exit(1);
  }
}

}  // namespace

int main() {
  ClaRegistry cla;
  check(!cla.current("alice"), "unregistered contributor should not be current");
  check(!cla.find("alice").has_value(), "find on unregistered contributor");

  bool threw_empty = false;
  try {
    cla.accept("", kClaVersion);
  } catch (const std::invalid_argument&) {
    threw_empty = true;
  }
  check(threw_empty, "empty contributor must throw");

  bool threw_stale = false;
  try {
    cla.accept("alice", kClaVersion + 1);
  } catch (const std::runtime_error&) {
    threw_stale = true;
  }
  check(threw_stale, "non-current CLA version must throw");

  const ClaAcceptance accepted = cla.accept("alice", kClaVersion);
  check(accepted.contributor == "alice" && accepted.version == kClaVersion,
        "CLA record");
  check(accepted.grant.keeps_copyright && accepted.grant.perpetual &&
            accepted.grant.worldwide && accepted.grant.non_exclusive &&
            accepted.grant.no_charge && accepted.grant.royalty_free &&
            accepted.grant.irrevocable && accepted.grant.sublicensable,
        "CLA grant flags");
  check(cla.current("alice"), "alice CLA should now be current");

  // DCO 1.1 per-commit checks.
  const Commit signed_commit{
      "1111111",
      "Alice",
      "alice@example.com",
      "feat: add thing\r\n\r\nSigned-off-by: Alice <alice@example.com>\r\n",
  };
  check(verify_dco(signed_commit).accepted, "valid DCO trailer");

  const Commit missing_trailer{
      "2222222",
      "Alice",
      "alice@example.com",
      "feat: no sign-off",
  };
  check(!verify_dco(missing_trailer).accepted &&
            verify_dco(missing_trailer).reason == "dco sign-off missing",
        "missing sign-off");

  const Commit body_only{
      "3333333",
      "Alice",
      "alice@example.com",
      "Signed-off-by: Alice <alice@example.com>\n\nNot a trailer",
  };
  check(!verify_dco(body_only).accepted &&
            verify_dco(body_only).reason == "dco sign-off missing",
        "sign-off in body must not count");

  const Commit malformed{
      "4444444",
      "Alice",
      "alice@example.com",
      "fix: bad trailer\n\nSigned-off-by: Alice <not-an-email>",
  };
  check(!verify_dco(malformed).accepted &&
            verify_dco(malformed).reason == "dco sign-off malformed",
        "malformed sign-off");

  const Commit mismatched{
      "5555555",
      "Alice",
      "alice@example.com",
      "fix: wrong author\n\nSigned-off-by: Bob <bob@example.com>",
  };
  check(!verify_dco(mismatched).accepted &&
            verify_dco(mismatched).reason == "dco sign-off does not match the author",
        "mismatched author");

  const Commit empty_sha{
      "",
      "Alice",
      "alice@example.com",
      "fix: no sha\n\nSigned-off-by: Alice <alice@example.com>",
  };
  check(!verify_dco(empty_sha).accepted, "empty sha rejected");

  // ContributionGate: CLA + all-or-nothing DCO enforcement.
  ContributionGate gate(cla);

  check(!gate.submit("bob", {signed_commit}).accepted,
        "contributor without current CLA must be rejected");
  check(gate.accepted_commits() == 0, "rejected CLA must record nothing");

  check(!gate.submit("alice", {}).accepted, "empty commit set rejected");
  check(gate.accepted_commits() == 0, "empty commit set records nothing");

  const SubmissionResult mixed =
      gate.submit("alice", {signed_commit, missing_trailer});
  check(!mixed.accepted, "mixed signed/unsigned submission must be rejected");
  check(gate.accepted_commits() == 0,
        "all-or-nothing: mixed submission must record nothing");

  const Commit signed_two{
      "6666666",
      "Alice",
      "alice@example.com",
      "test: second commit\n\nReviewed-by: Bob <bob@example.com>\nSigned-off-by: Alice <alice@example.com>",
  };
  const SubmissionResult ok = gate.submit("alice", {signed_commit, signed_two});
  check(ok.accepted, "fully signed submission with current CLA must pass");
  check(gate.accepted_commits() == 2, "accepted commits recorded");

  std::cout << "COM-02 CLA and DCO enforcement passed\n";
}
