// BAK-13 acceptance: "Unsigned endpoint never Ready". A registration
// without a valid developer signature is refused before anything is
// written; a signed one must still pass the endpoint challenge; a
// verified registration writes a Ready slot with the 60 s heartbeat TTL;
// nonces are single-use; donor tokens read only their own game's .pkB and
// write session events — cross-game reads are denied.
#include "poko/matchmaker/byo_registration.hpp"
#include "poko/matchmaker/donor_staging.hpp"

#include <iostream>

namespace {
int errors = 0;
void check(bool ok, const char* what) {
  if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
}
using namespace poko::matchmaker;
using Byo = ByoRegistration;
namespace net = poko::net;

Byo::Request req(const std::string& game = "g1", const std::string& endpoint = "10.0.0.1:9000") {
  Byo::Request r;
  r.game_id = game;
  r.version = "1.0.0";
  r.endpoint = endpoint;
  r.region = "eu-west";
  r.nonce = "n1";
  return r;
}
std::vector<std::uint8_t> key(std::uint8_t b) { return std::vector<std::uint8_t>(32, b); }
} // namespace

int main() {
  SlotRegistry reg;
  Byo byo(reg);
  byo.add_developer_key("dev1", key(0xAA));

  // The headline: an unsigned endpoint never reaches Ready.
  auto unsigned_req = req();
  check(byo.register_slot(unsigned_req, "dev1", 0) == Byo::Register::bad_signature, "unsigned refused");
  check(reg.find("byo:g1:n1") == nullptr, "nothing was written for the unsigned request");

  // Wrong key refused too.
  auto wrong_key = req();
  wrong_key.developer_sig = std::vector<std::uint8_t>(32, 0);
  check(byo.register_slot(wrong_key, "dev1", 0) == Byo::Register::bad_signature, "bad MAC refused");

  // Signed but no challenge (unreachable endpoint): still never Ready.
  auto signed_req = req();
  const auto mac = net::hmac_sha256(key(0xAA),
                                    reinterpret_cast<const std::uint8_t*>(Byo::canonical(signed_req).data()),
                                    Byo::canonical(signed_req).size());
  signed_req.developer_sig = mac;
  check(byo.register_slot(signed_req, "dev1", 5) == Byo::Register::challenge_failed,
        "signed but unchallenged endpoint refused");
  check(reg.find("byo:g1:n1") == nullptr, "unchallenged endpoint wrote nothing");

  // Signed + challenged: Ready slot written, bound to the game.
  bool challenged = false;
  byo.set_challenge([&](const std::string& endpoint, const std::vector<std::uint8_t>& expected) {
    check(endpoint == "10.0.0.1:9000", "challenge went to the registered endpoint");
    check(expected.size() == 32, "challenge value is a fresh 32-byte probe");
    challenged = true;
    return expected; // the endpoint echoes the probe
  });
  check(byo.register_slot(signed_req, "dev1", 10) == Byo::Register::registered, "verified registration accepted");
  check(challenged, "endpoint was actually challenged");
  const auto* slot = reg.find("byo:g1:n1");
  check(slot != nullptr && slot->state == SlotRegistry::State::ready, "verified registration wrote Ready");
  check(slot->game_id == "g1" && slot->source == SlotRegistry::Source::byo, "slot bound to the game, BYO source");

  // Replay: the same nonce is single-use, even with a valid signature.
  auto replay = req();
  replay.developer_sig = net::hmac_sha256(key(0xAA),
                                          reinterpret_cast<const std::uint8_t*>(Byo::canonical(replay).data()),
                                          Byo::canonical(replay).size());
  check(byo.register_slot(replay, "dev1", 11) == Byo::Register::nonce_reused, "replayed nonce refused");

  // Tamper one canonical field after signing: signature no longer holds.
  auto tampered = req();
  tampered.endpoint = "10.0.0.9:9999"; // different endpoint than signed
  tampered.developer_sig = net::hmac_sha256(key(0xAA),
                                            reinterpret_cast<const std::uint8_t*>(
                                                Byo::canonical(req()).data()),
                                            Byo::canonical(req()).size());
  check(byo.register_slot(tampered, "dev1", 12) == Byo::Register::bad_signature, "tampered payload refused");

  // Donor token scoping: own game's .pkB and session events allowed;
  // cross-game reads and everything else denied (IDN-06 gate).
  const auto token = byo.mint_donor_token("g1", "n1");
  check(token.has_value(), "token minted after the verified registration");
  check(token->token.size() == 6 + 64 && token->token.rfind("donor-", 0) == 0,
        "token is a full digest hex, not a slice of the literal");
  check(Byo::donor_allowed(*token, Byo::Perm::read_own_pkb, "g1"), "own game .pkB read allowed");
  check(Byo::donor_allowed(*token, Byo::Perm::write_session_events, "g1"), "own session-event write allowed");
  check(!Byo::donor_allowed(*token, Byo::Perm::read_own_pkb, "g2"), "cross-game read denied");
  check(Byo::donor_allowed(*token, Byo::Perm::read_own_pkb, "g1"), "own-game read still allowed after a denial");

  // Token minting requires a verified registration; unknown nonce -> no.
  check(!byo.mint_donor_token("g1", "never-seen").has_value(), "no token without a verified registration");

  // Registry caps still apply through the gate: a 4th platform slot for a
  // game is refused (BYO source here, so platform cap is bypassed, but a
  // duplicate slot id — same nonce — is a registry refusal).
  auto dup = req();
  dup.developer_sig = net::hmac_sha256(key(0xAA),
                                       reinterpret_cast<const std::uint8_t*>(Byo::canonical(dup).data()),
                                       Byo::canonical(dup).size());
  check(byo.register_slot(dup, "dev1", 13) == Byo::Register::nonce_reused, "duplicate registration is a replay");

  // The written slot follows the registry heartbeat rules: 60 s silence
  // flips it Dead.
  check(reg.platform_ccu(70) == 0, "silent BYO slot expired by the registry TTL");
  check(reg.find("byo:g1:n1")->state == SlotRegistry::State::dead, "missing heartbeat flips to Dead");

  // COM-04 acceptance: "Staging before production". A fresh gate over the
  // same BAK-13 seam: a registered donor enters staging, production is
  // refused for the full 72 h over a live slot, the first 30 days admit
  // trusted contributors only, withdrawal is a 24 h notice, and coming
  // back later restarts staging (no penalty).
  {
    SlotRegistry sreg;
    Byo sbyo(sreg);
    sbyo.add_developer_key("dev1", key(0xAA));
    sbyo.set_challenge([](const std::string&, const std::vector<std::uint8_t>& expected) { return expected; });
    DonorStaging gate(sbyo, sreg); // platform start tick 0: rollout is the first 30 days
    const auto signed_at = [&](const std::string& nonce) {
      auto r = req("g1", "10.0.0.1:9000");
      r.nonce = nonce;
      r.developer_sig = net::hmac_sha256(key(0xAA),
                                         reinterpret_cast<const std::uint8_t*>(Byo::canonical(r).data()),
                                         Byo::canonical(r).size());
      return r;
    };

    // Untrusted during the rollout: refused before any write, so the same
    // request stays usable by the trusted enrollment that follows.
    check(gate.enroll("donor1", false, signed_at("s1"), "dev1", 1000) ==
              DonorStaging::Enroll::trusted_only_rollout,
          "untrusted donor refused during the 30-day rollout");
    check(gate.node("donor1") == nullptr && sreg.find("byo:g1:s1") == nullptr,
          "refused rollout enrollment wrote nothing");
    check(gate.enroll("donor1", true, signed_at("s1"), "dev1", 1000) == DonorStaging::Enroll::staged,
          "trusted donor staged");
    check(gate.phase_of("donor1", 1000) == DonorStaging::Phase::staging, "new donor starts in staging");

    // The headline: production refused while staging, consuming nothing.
    check(gate.admit("donor1", DonorStaging::Pool::production, 1000) ==
              DonorStaging::Admit::staging_before_production,
          "production refused during staging");
    check(sreg.find("byo:g1:s1")->players == 0, "refused production admission consumed no seat");

    // Staging traffic is admitted and takes a real seat.
    check(gate.admit("donor1", DonorStaging::Pool::staging, 1000) == DonorStaging::Admit::admitted,
          "staging traffic admitted");
    check(sreg.find("byo:g1:s1")->players == 1, "staging admission took a real seat");
    check(sreg.release("byo:g1:s1"), "staging seat released");

    // One tick before 72 h: still refused. At exactly 72 h over a live
    // slot: promoted, and production admits.
    const std::uint64_t window = DonorStaging::kStagingTicks;
    check(window == 72ull * 3600, "the staging window is 72 h");
    (void)sreg.heartbeat("byo:g1:s1", 0, 1000 + window - 1);
    check(gate.admit("donor1", DonorStaging::Pool::production, 1000 + window - 1) ==
              DonorStaging::Admit::staging_before_production,
          "production still refused one tick early");
    check(gate.admit("donor1", DonorStaging::Pool::production, 1000 + window) ==
              DonorStaging::Admit::admitted,
          "production admitted after the 72 h window");
    check(gate.phase_of("donor1", 1000 + window) == DonorStaging::Phase::production, "donor promoted to production");
    check(sreg.find("byo:g1:s1")->players == 1, "production admission took a real seat");
    check(gate.admit("donor1", DonorStaging::Pool::staging, 1000 + window) ==
              DonorStaging::Admit::staging_closed,
          "staging pool closes on promotion");
    check(sreg.release("byo:g1:s1"), "production seat released");

    // A dead slot is not proof of a 72 h run: the clock elapses, the node
    // is not promoted.
    check(gate.enroll("donor2", true, signed_at("s2"), "dev1", 2000) == DonorStaging::Enroll::staged,
          "second donor staged");
    check(gate.advance(2000 + window) == 0, "dead-slot donor not promoted");
    check(gate.phase_of("donor2", 2000 + window) == DonorStaging::Phase::staging,
          "dead-slot donor stays in staging");

    // Withdrawal: 24 h notice, no new production placements, then the
    // registry drain; no penalty on the way back.
    const std::uint64_t t_withdraw = 1000 + window + 100;
    check(gate.request_withdrawal("donor1", t_withdraw), "withdrawal notice accepted");
    check(gate.phase_of("donor1", t_withdraw) == DonorStaging::Phase::withdrawing, "donor is withdrawing");
    check(gate.admit("donor1", DonorStaging::Pool::production, t_withdraw) ==
              DonorStaging::Admit::withdrawing,
          "no new production placements during the notice");
    check(!gate.request_withdrawal("donor1", t_withdraw + 1), "withdrawal cannot be requested twice");
    check(gate.advance(t_withdraw + DonorStaging::kWithdrawNoticeTicks - 1) == 0, "notice not over one tick early");
    check(gate.phase_of("donor1", t_withdraw + DonorStaging::kWithdrawNoticeTicks) ==
              DonorStaging::Phase::withdrawn,
          "donor withdrawn after 24 h");
    check(sreg.find("byo:g1:s1")->state == SlotRegistry::State::draining, "slot handed to the graceful drain");
    check(gate.admit("donor1", DonorStaging::Pool::production, t_withdraw + DonorStaging::kWithdrawNoticeTicks) ==
              DonorStaging::Admit::withdrawn,
          "withdrawn donor takes no production traffic");

    const std::uint64_t t_return = t_withdraw + DonorStaging::kWithdrawNoticeTicks + 1000;
    check(gate.enroll("donor1", true, signed_at("s3"), "dev1", t_return) == DonorStaging::Enroll::staged,
          "withdrawn donor may return");
    check(gate.phase_of("donor1", t_return) == DonorStaging::Phase::staging, "returning donor restarts staging");
    check(gate.admit("donor1", DonorStaging::Pool::production, t_return) ==
              DonorStaging::Admit::staging_before_production,
          "returning donor production-refused until restaged");

    // After 30 days trust is no longer required, but staging still is.
    const std::uint64_t t_open = DonorStaging::kTrustedRolloutTicks + 1;
    check(gate.enroll("donor3", false, signed_at("s4"), "dev1", t_open) == DonorStaging::Enroll::staged,
          "untrusted donor staged after the rollout");
    check(gate.phase_of("donor3", t_open) == DonorStaging::Phase::staging, "post-rollout donor starts in staging");
    check(gate.enroll("donor3", true, signed_at("s5"), "dev1", t_open + 1) ==
              DonorStaging::Enroll::duplicate_node,
          "an active node cannot enroll twice");

    // Fail-closed through the registration gate: unsigned never enrolls.
    auto unsigned_enroll = signed_at("s6");
    unsigned_enroll.developer_sig.clear();
    check(gate.enroll("donor4", false, unsigned_enroll, "dev1", t_open + 2) ==
              DonorStaging::Enroll::registration_refused,
          "unsigned enrollment refused");
    check(gate.node("donor4") == nullptr && sreg.find("byo:g1:s6") == nullptr,
          "refused registration wrote nothing");
    check(gate.admit("ghost", DonorStaging::Pool::production, t_open) == DonorStaging::Admit::unknown_node,
          "unknown donor refused");
  }

  if (errors == 0) std::cout << "OK: all BYO registration checks passed\n";
  else std::cout << errors << " check(s) FAILED\n";
  return errors == 0 ? 0 : 1;
}
