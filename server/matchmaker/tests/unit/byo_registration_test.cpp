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

    // One field-named enrollment; capacity 20 is the per-slot cap, and the
    // COM-04 checks pass one entity ("alice") unless they say otherwise.
    const auto enroll = [&](const std::string& node, const std::string& entity, bool trusted,
                            std::uint32_t capacity, const Byo::Request& r, std::uint64_t now) {
      DonorStaging::Enrollment e;
      e.node_id = node;
      e.entity_id = entity;
      e.geo = "geo:de:berlin";
      e.capacity = capacity;
      e.trusted = trusted;
      e.registration = r;
      e.developer_key_id = "dev1";
      e.now_tick = now;
      return gate.enroll(e);
    };

    // Untrusted during the rollout: refused before any write, so the same
    // request stays usable by the trusted enrollment that follows.
    check(enroll("donor1", "alice", false, 20, signed_at("s1"), 1000) ==
              DonorStaging::Enroll::trusted_only_rollout,
          "untrusted donor refused during the 30-day rollout");
    check(gate.node("donor1") == nullptr && sreg.find("byo:g1:s1") == nullptr,
          "refused rollout enrollment wrote nothing");
    check(enroll("donor1", "alice", true, 20, signed_at("s1"), 1000) == DonorStaging::Enroll::staged,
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
    check(enroll("donor2", "alice", true, 20, signed_at("s2"), 2000) == DonorStaging::Enroll::staged,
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
    check(enroll("donor1", "alice", true, 20, signed_at("s3"), t_return) == DonorStaging::Enroll::staged,
          "withdrawn donor may return");
    check(gate.phase_of("donor1", t_return) == DonorStaging::Phase::staging, "returning donor restarts staging");
    check(gate.admit("donor1", DonorStaging::Pool::production, t_return) ==
              DonorStaging::Admit::staging_before_production,
          "returning donor production-refused until restaged");

    // After 30 days trust is no longer required, but staging still is.
    const std::uint64_t t_open = DonorStaging::kTrustedRolloutTicks + 1;
    check(enroll("donor3", "alice", false, 20, signed_at("s4"), t_open) == DonorStaging::Enroll::staged,
          "untrusted donor staged after the rollout");
    check(gate.phase_of("donor3", t_open) == DonorStaging::Phase::staging, "post-rollout donor starts in staging");
    check(enroll("donor3", "alice", true, 20, signed_at("s5"), t_open + 1) ==
              DonorStaging::Enroll::duplicate_node,
          "an active node cannot enroll twice");

    // Fail-closed through the registration gate: unsigned never enrolls.
    auto unsigned_enroll = signed_at("s6");
    unsigned_enroll.developer_sig.clear();
    check(enroll("donor4", "alice", false, 20, unsigned_enroll, t_open + 2) ==
              DonorStaging::Enroll::registration_refused,
          "unsigned enrollment refused");
    check(gate.node("donor4") == nullptr && sreg.find("byo:g1:s6") == nullptr,
          "refused registration wrote nothing");
    check(gate.admit("ghost", DonorStaging::Pool::production, t_open) == DonorStaging::Admit::unknown_node,
          "unknown donor refused");
  }

  // COM-05 acceptance: "Ten nodes max per entity" — anti-capture caps one
  // verified entity at ten held nodes, every node carries a geo tag, and a
  // node seats no more players than the capacity it declared.
  {
    SlotRegistry creg;
    Byo cbyo(creg);
    cbyo.add_developer_key("dev1", key(0xAA));
    cbyo.set_challenge([](const std::string&, const std::vector<std::uint8_t>& expected) { return expected; });
    DonorStaging gate(cbyo, creg);
    const auto signed_at = [&](const std::string& nonce) {
      auto r = req("g1", "10.0.0.1:9000");
      r.nonce = nonce;
      r.developer_sig = net::hmac_sha256(key(0xAA),
                                         reinterpret_cast<const std::uint8_t*>(Byo::canonical(r).data()),
                                         Byo::canonical(r).size());
      return r;
    };
    const auto enroll = [&](const std::string& node, const std::string& entity, const std::string& geo,
                            std::uint32_t capacity, const std::string& nonce, std::uint64_t now) {
      DonorStaging::Enrollment e;
      e.node_id = node;
      e.entity_id = entity;
      e.geo = geo;
      e.capacity = capacity;
      e.trusted = true;
      e.registration = signed_at(nonce);
      e.developer_key_id = "dev1";
      e.now_tick = now;
      return gate.enroll(e);
    };

    // Ten nodes fill the entity's holding; each keeps its geo tag and
    // declared capacity.
    std::uint32_t staged_count = 0;
    for (int i = 0; i < 10; ++i) {
      if (enroll("n" + std::to_string(i), "alice", "geo:de:berlin", 20, "a" + std::to_string(i), 1000) ==
          DonorStaging::Enroll::staged)
        ++staged_count;
    }
    check(staged_count == 10u, "ten nodes from one entity staged");
    const auto* n0 = gate.node("n0");
    check(n0 != nullptr && n0->entity_id == "alice" && n0->geo == "geo:de:berlin" && n0->capacity == 20u,
          "node records its entity, geo tag and declared capacity");
    check(gate.entity_usage("alice").nodes == 10u && gate.entity_usage("alice").capacity == 200u,
          "entity holds ten nodes and the 200 seats they claim");

    // The eleventh is refused before the registration gate: no node, no
    // slot, and the signed request stays unspent.
    check(enroll("n10", "alice", "geo:de:berlin", 20, "a10", 1001) == DonorStaging::Enroll::entity_node_cap,
          "eleventh node for the same entity refused");
    check(gate.node("n10") == nullptr && creg.find("byo:g1:a10") == nullptr, "capped enrollment wrote nothing");

    // The cap is per entity, not global.
    check(enroll("b0", "bob", "geo:fr:paris", 8, "b0", 1002) == DonorStaging::Enroll::staged,
          "a second entity still stages its own node");
    check(gate.entity_usage("bob").nodes == 1u && gate.entity_usage("bob").capacity == 8u, "usage is per entity");
    check(gate.entity_usage("alice").nodes == 10u, "alice's count is unaffected by bob");
    check(gate.entity_usage("carol").nodes == 0u && gate.entity_usage("carol").capacity == 0u,
          "an entity with no nodes holds nothing");

    // Geo-tagged: an empty tag, or one too long to bound, is refused.
    check(enroll("g0", "carol", "", 20, "g0", 1003) == DonorStaging::Enroll::geo_required, "geo tag required");
    check(enroll("g1", "carol", std::string(DonorStaging::kMaxGeoTagLength + 1, 'g'), 20, "g1", 1004) ==
              DonorStaging::Enroll::geo_required,
          "oversized geo tag refused");
    check(gate.node("g0") == nullptr && gate.node("g1") == nullptr, "untagged nodes wrote nothing");

    // Capacity-capped: a node cannot declare more seats than the per-slot
    // player cap, and it seats no more than it declared.
    check(enroll("c0", "carol", "geo:us:nyc", DonorStaging::kMaxNodeCapacity + 1, "c0", 1005) ==
              DonorStaging::Enroll::capacity_out_of_range,
          "capacity above the per-slot cap refused");
    check(enroll("c1", "carol", "geo:us:nyc", 0, "c1", 1006) == DonorStaging::Enroll::capacity_out_of_range,
          "zero capacity refused");

    // Both ids are mandatory — an empty entity id would pool unattributed
    // nodes under "" for the ten-node cap — and the declared seats must fit
    // the signed request's max_players, not just the per-slot cap.
    check(enroll("", "carol", "geo:us:nyc", 2, "id0", 1008) == DonorStaging::Enroll::invalid_identity,
          "an empty node id is refused");
    check(enroll("id1", "", "geo:us:nyc", 2, "id1", 1009) == DonorStaging::Enroll::invalid_identity,
          "an empty entity id is refused");
    check(gate.node("") == nullptr && gate.node("id1") == nullptr && gate.entity_usage("").nodes == 0u,
          "identity refusals wrote no node and pooled nothing");
    check(enroll("id0", "dave", "geo:us:nyc", 2, "id0", 1010) == DonorStaging::Enroll::staged,
          "the identity refusals burned no nonce");
    Byo::Request two_seats = req("g1", "10.0.0.1:9000");
    two_seats.nonce = "cap0";
    two_seats.max_players = 2;
    two_seats.developer_sig =
        net::hmac_sha256(key(0xAA), reinterpret_cast<const std::uint8_t*>(Byo::canonical(two_seats).data()),
                         Byo::canonical(two_seats).size());
    DonorStaging::Enrollment over_cap;
    over_cap.node_id = "cap0";
    over_cap.entity_id = "dave";
    over_cap.geo = "geo:us:nyc";
    over_cap.capacity = 3;
    over_cap.trusted = true;
    over_cap.registration = two_seats;
    over_cap.developer_key_id = "dev1";
    over_cap.now_tick = 1011;
    check(gate.enroll(over_cap) == DonorStaging::Enroll::capacity_exceeds_registration,
          "seats above the signed max_players are refused");
    check(gate.node("cap0") == nullptr && creg.find("byo:g1:cap0") == nullptr,
          "the over-cap enrollment consumed no slot");
    over_cap.capacity = 2; // the same signed request, still unspent
    check(gate.enroll(over_cap) == DonorStaging::Enroll::staged,
          "the two-seat request stages at its own ceiling");

    check(enroll("c2", "carol", "geo:us:nyc", 2, "c2", 1007) == DonorStaging::Enroll::staged, "two-seat node staged");
    check(gate.admit("c2", DonorStaging::Pool::staging, 1007) == DonorStaging::Admit::admitted,
          "first declared seat admitted");
    check(gate.admit("c2", DonorStaging::Pool::staging, 1007) == DonorStaging::Admit::admitted,
          "second declared seat admitted");
    check(gate.admit("c2", DonorStaging::Pool::staging, 1007) == DonorStaging::Admit::node_capacity_full,
          "a third player is refused at the declared capacity");
    check(creg.find("byo:g1:c2")->players == 2u, "the node is seated exactly at its declared capacity");
    check(creg.release("byo:g1:c2"), "declared seat released");
    check(gate.admit("c2", DonorStaging::Pool::staging, 1007) == DonorStaging::Admit::admitted,
          "the freed seat admits again");

    // Withdrawal frees the entity's seat once the notice has run and the
    // slot is drained: the cap limits held supply, not lifetime joins.
    const std::uint64_t t_notice_over = 2000 + DonorStaging::kWithdrawNoticeTicks;
    check(gate.request_withdrawal("n0", 2000), "alice gives one node its notice");
    check(gate.entity_usage("alice").nodes == 10u, "a withdrawing node still counts until its slot drains");
    check(gate.phase_of("n0", t_notice_over) == DonorStaging::Phase::withdrawn, "node withdrawn after the notice");
    check(gate.entity_usage("alice").nodes == 9u, "withdrawal frees the entity's seat");

    // A node id stays with the entity that first enrolled it, even after
    // withdrawal, so supply cannot move accounts to reset attribution.
    check(enroll("n0", "bob", "geo:fr:paris", 20, "bx", t_notice_over) ==
              DonorStaging::Enroll::node_owned_by_other,
          "another entity cannot take over a withdrawn node id");
    check(gate.entity_usage("bob").nodes == 1u, "the refused takeover added nothing to bob");
    check(enroll("n0", "alice", "geo:de:berlin", 20, "a0b", t_notice_over) == DonorStaging::Enroll::staged,
          "the owning entity may re-enroll its withdrawn node");
    check(gate.entity_usage("alice").nodes == 10u, "alice is back at ten held nodes");
    check(enroll("n10", "alice", "geo:de:berlin", 20, "a10", t_notice_over + 1) ==
              DonorStaging::Enroll::entity_node_cap,
          "eleventh refused again at ten; the first refusal burned no nonce");

    const std::uint64_t t_free = t_notice_over + 2 + DonorStaging::kWithdrawNoticeTicks;
    check(gate.request_withdrawal("n1", t_notice_over + 2), "second node gets its notice");
    check(gate.phase_of("n1", t_free) == DonorStaging::Phase::withdrawn, "second node withdrawn after its notice");
    check(enroll("n10", "alice", "geo:de:berlin", 20, "a10", t_free) == DonorStaging::Enroll::staged,
          "a freed seat lets the same signed request stage");
    check(gate.entity_usage("alice").nodes == 10u && gate.entity_usage("alice").capacity == 200u,
          "alice again holds ten nodes and 200 seats");
  }

  if (errors == 0) std::cout << "OK: all BYO registration checks passed\n";
  else std::cout << errors << " check(s) FAILED\n";
  return errors == 0 ? 0 : 1;
}
