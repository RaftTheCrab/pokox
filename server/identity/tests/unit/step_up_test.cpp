// IDN-03 acceptance: a sign-in from a new device lands at Basic and requires
// OTP step-up before spending; step-up binds the device at Device trust; a
// wrong code never binds; a revoked device cannot step up back to trust.
#include "poko/identity/step_up.hpp"
#include "poko/identity/contributor.hpp"
#include "poko/identity/cla_dco.hpp"
#include "poko/identity/onboarding.hpp"
#include "poko/identity/council.hpp"
#include "poko/mod/audit.hpp"
#include "poko/mod/case_book.hpp"
#include "poko/mod/dashboard.hpp"
#include "poko/mod/drilldown.hpp"
#include "poko/mod/appeal.hpp"
#include "poko/mod/precision.hpp"
#include "poko/economy/ledger.hpp"
#include "poko/economy/idempotency.hpp"
#include "poko/economy/sinks.hpp"
#include "poko/economy/rate.hpp"
#include "poko/economy/reversal.hpp"
#include "poko/economy/shares.hpp"
#include "poko/identity/device_graph.hpp"
#include "poko/economy/curve.hpp"
#include "poko/economy/exchange.hpp"
#include "poko/economy/market.hpp"
#include "poko/economy/dividend.hpp"
#include "poko/economy/prestige.hpp"
#include "poko/economy/cloud_save.hpp"
#include "poko/economy/leaderboard.hpp"
#include "poko/economy/cosmetics.hpp"
#include "poko/mod/chat_report.hpp"
#include "poko/economy/faucet.hpp"
#include "poko/economy/fraud.hpp"
#include "poko/economy/wash_trade.hpp"
#include "poko/mod/hash_key.hpp"

#include <locale>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace poko::identity;

// The council is advisory only: none of these powers may exist on it.
template <typename T>
concept CanBan = requires(T& c) { c.ban(std::string{}); };
template <typename T>
concept CanSuspend = requires(T& c) { c.suspend(std::string{}); };
template <typename T>
concept CanSetBalance = requires(T& c) { c.set_balance(std::string{}, 1); };
template <typename T>
concept CanPublishRelease = requires(T& c) { c.publish_release(std::string{}); };

int main() {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  InMemoryAccountStore store;
  SignInService sign_in(store);
  DeviceBindingService devices(store);
  StepUpService step_up(store, devices);

  auto account = sign_in.sign_in({"fb-uid-1", "a@b.c", "Alice"});
  const auto& uid = account.user_id;

  // Sign-in from a brand-new device: no silent binding, lands at Basic.
  auto landing = devices.bind_on_sign_in(uid, "dev-new", /*trust_on_new_device=*/false);
  check(!landing.newly_bound, "bare sign-in does not bind a new device");
  check(landing.trust == TrustLevel::kBasic, "new device lands at Basic");
  bool denied = false;
  try { step_up.require_device_trust(uid, "dev-new"); } catch (const std::runtime_error&) { denied = true; }
  check(denied, "spend refused before step-up (fail closed)");

  // Step-up with a wrong code never binds.
  step_up.begin_step_up(uid, "dev-new", "123456");
  bool wrong_rejected = false;
  try { step_up.complete_step_up(uid, "dev-new", "000000"); } catch (const std::runtime_error&) { wrong_rejected = true; }
  check(wrong_rejected, "wrong OTP rejected");
  check(!devices.device_trusted(uid, "dev-new"), "wrong OTP does not bind the device");

  // Correct code binds the device at Device trust and unlocks spending.
  auto done = step_up.complete_step_up(uid, "dev-new", "123456");
  check(done.newly_bound && done.trust == TrustLevel::kDevice, "step-up binds at Device trust");
  bool allowed = true;
  try { step_up.require_device_trust(uid, "dev-new"); } catch (const std::runtime_error&) { allowed = false; }
  check(allowed, "spend allowed after step-up");

  // Single-use code: replaying the same OTP cannot bind again.
  bool replay_rejected = false;
  try { step_up.complete_step_up(uid, "dev-new", "123456"); } catch (const std::runtime_error&) { replay_rejected = true; }
  check(replay_rejected, "OTP is single-use");

  // A revoked device cannot recover trust by knowing an OTP.
  devices.revoke_device(uid, "dev-new");
  step_up.begin_step_up(uid, "dev-new", "654321");
  auto revoked = step_up.complete_step_up(uid, "dev-new", "654321");
  check(revoked.revoked, "revoked device reports revoked at step-up");
  check(!devices.device_trusted(uid, "dev-new"), "revoked device does not regain trust via OTP");
  denied = false;
  try { step_up.require_device_trust(uid, "dev-new"); } catch (const std::runtime_error&) { denied = true; }
  check(denied, "spend stays refused for revoked device");

  // MOD-01: moderator hash keys are device-bound, single-use and 24h.
  {
    using namespace poko::moderation;
    constexpr std::uint64_t t0 = 1'000'000;
    ModeratorKeyService keys("server-secret");
    auto issued = keys.issue("mod-1", "shift-a", "nonce-1", "dev-mod", t0);
    check(issued.ok(), "key issued");
    check(issued.key.token.size() == 64, "token is 64 hex chars");
    check(issued.key.key_hash.size() == 64, "key hash is 64 hex chars");
    check(issued.key.expires_at == t0 + kKeyLifetimeSeconds, "key lives 24 hours");
    check(issued.key.token != issued.key.key_hash, "token is stored only as a hash");
    check(keys.issued_count() == 1, "issued key recorded once");

    auto again = keys.issue("mod-1", "shift-a", "nonce-1", "dev-mod", t0);
    check(again.key.token == issued.key.token, "issuance is deterministic per nonce");
    check(keys.issued_count() == 1, "replaying a nonce stores one key");

    auto wrong = keys.claim(issued.key.token, "report-1", "dev-other", t0 + 60);
    check(wrong.error == KeyError::wrong_device, "wrong device rejected");
    check(keys.claims().empty(), "wrong device writes no audit row");

    auto claimed = keys.claim(issued.key.token, "report-1", "dev-mod", t0 + 60);
    check(claimed.ok(), "key claimed once");
    check(claimed.claim.moderator_id == "mod-1" &&
              claimed.claim.report_id == "report-1",
          "claim names moderator and report");
    check(claimed.claim.key_hash == issued.key.key_hash, "claim audits keyHash");
    check(keys.claims().size() == 1, "claim appended to the audit trail");
    check(keys.shift_case_open("mod-1", t0 + 61), "one case per shift is open");

    auto reuse = keys.claim(issued.key.token, "report-2", "dev-mod", t0 + 120);
    check(reuse.error == KeyError::already_used, "reused key rejected");
    check(keys.claims().size() == 1, "reuse writes no audit row");

    auto second = keys.issue("mod-1", "shift-a", "nonce-2", "dev-mod", t0);
    auto blocked = keys.claim(second.key.token, "report-2", "dev-mod", t0 + 180);
    check(blocked.error == KeyError::shift_case_open,
          "second case refused while one is open");

    keys.resolve_case("mod-1");
    auto next = keys.claim(second.key.token, "report-2", "dev-mod", t0 + 200);
    check(next.ok(), "second case allowed after resolving the first");

    // A claim older than two hours stops holding the moderator; the key stays spent.
    auto stale = keys.issue("mod-2", "shift-b", "nonce-3", "dev-mod-2", t0);
    check(keys.claim(stale.key.token, "report-3", "dev-mod-2", t0 + 10).ok(),
          "stale-case key claimed");
    auto fresh = keys.issue("mod-2", "shift-b", "nonce-4", "dev-mod-2", t0);
    auto after_timeout_claim = keys.claim(fresh.key.token, "report-4", "dev-mod-2",
                                    t0 + 10 + kClaimTimeoutSeconds);
    check(after_timeout_claim.ok(), "two-hour stale claim stops holding the moderator");
    auto stale_reuse = keys.claim(stale.key.token, "report-5", "dev-mod-2",
                                  t0 + 20 + kClaimTimeoutSeconds);
    check(stale_reuse.error == KeyError::already_used, "timed-out key is still spent");

    auto old = keys.issue("mod-3", "shift-c", "nonce-5", "dev-mod-3", t0);
    auto expired = keys.claim(old.key.token, "report-6", "dev-mod-3",
                              t0 + kKeyLifetimeSeconds);
    check(expired.error == KeyError::expired, "24-hour-old key rejected");

    check(issue_key("", "m", "s", "n", "d", t0).error == KeyError::empty_secret,
          "issuance needs a secret");
    check(issue_key("secret", "", "s", "n", "d", t0).error == KeyError::empty_moderator,
          "issuance needs a moderator");
    check(issue_key("secret", "m", "s", "n", "", t0).error == KeyError::empty_device,
          "issuance needs a device");
    check(issue_key("other-secret", "m", "s", "n", "d", t0).key.token !=
              issue_key("secret", "m", "s", "n", "d", t0).key.token,
          "different secrets derive different tokens");

    check(name(KeyError::already_used) == "already_used", "key error has a name");
    check(!moderator_explanation(KeyError::shift_case_open).empty(),
          "key error has an explanation");
    check(moderator_explanation(KeyError::none).empty(), "none has no explanation");
  }

  // MOD-02: audit is append-only, keeps a monotonic clock, exports deterministically.
  {
    using namespace poko::moderation;
    ImmutableAuditLog log;
    auto first = log.append("mod-1", "mod.claim", "report-1", R"({"keyHash":"ab"})", 100);
    check(first.ok() && first.entry.sequence == 1, "first audit row gets sequence 1");
    check(log.append("mod-1", "mod.warn", "player-9", "", 200).ok(), "append accepted");
    check(log.append("mod-2", "mod.resolve", "report-1", "{}", 300).ok(), "append accepted");
    check(log.size() == 3, "three rows retained");
    check(log.entries()[1].detail == "{}", "empty detail normalises to {}");
    check(log.append("", "mod.warn", "p", "", 400).error == AuditError::empty_actor,
          "actor required");
    check(log.append("m", "", "p", "", 400).error == AuditError::empty_action,
          "action required");
    check(log.append("m", "a", "", "", 400).error == AuditError::empty_subject,
          "subject required");
    check(log.append("m", "a", "p", "", 99).error == AuditError::clock_regressed,
          "clock cannot go backwards");
    check(log.size() == 3, "rejected appends change nothing");

    auto day = export_audit(log, 1, 2, 500);
    check(day.ok() && day.export_.count == 2, "export covers the requested range");
    check(day.export_.sha256.size() == 64, "export carries a sha256");
    check(day.export_.payload.find("\"seq\":1") != std::string::npos,
          "payload starts at sequence 1");
    check(day.export_.payload.find("\"seq\":3") == std::string::npos,
          "payload stops at the range end");
    check(day.export_.payload.back() == '\n', "payload is newline terminated");

    auto repeat = export_audit(log, 1, 2, 999);
    check(repeat.export_.payload == day.export_.payload &&
              repeat.export_.sha256 == day.export_.sha256,
          "export is deterministic");
    auto empty = export_audit(log, 10, 20, 500);
    check(empty.ok() && empty.export_.count == 0 && empty.export_.payload.empty(),
          "empty range exports nothing");
    check(export_audit(log, 2, 1, 500).error == AuditError::range_reversed,
          "reversed range rejected");

    check(name(AuditError::clock_regressed) == "clock_regressed",
          "audit error has a name");
    check(!studio_explanation(AuditError::range_reversed).empty(),
          "audit error has an explanation");
    check(studio_explanation(AuditError::none).empty(), "none has no explanation");
  }

  // MOD-06: case lifecycle and the two-hour claim timeout.
  {
    using namespace poko::moderation;
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    check(cases.open_case("c1", {"r1"}, "game", 100) == CaseError::none,
          "case opens");
    check(cases.find("c1")->status == CaseStatus::open, "new case is Open");
    check(cases.open_case("c1", {"r1"}, "game", 101) == CaseError::duplicate_case,
          "duplicate id refused");
    check(cases.open_case("", {"r1"}, "game", 100) == CaseError::empty_case,
          "case id required");
    check(cases.open_case("cx", {}, "game", 100) == CaseError::empty_reports,
          "reports required");
    check(cases.open_case("c2", {"r2"}, "game", 100) == CaseError::none,
          "second case opens");

    check(cases.claim("c1", "mod-a", "hash-a", 200) == CaseError::none,
          "case claimed");
    check(cases.find("c1")->status == CaseStatus::claimed &&
              cases.find("c1")->claimed_by == "mod-a",
          "claim names the moderator");
    check(cases.claim("c1", "mod-b", "hash-b", 210) == CaseError::wrong_status,
          "second claim refused");
    check(cases.start_review("c1", "mod-b", 220) == CaseError::not_owner,
          "other moderator cannot review");
    check(cases.start_review("c1", "mod-a", 230) == CaseError::none,
          "owner starts review");
    check(cases.start_vote("c1", "mod-a", 240) == CaseError::none,
          "review moves to voting");
    check(cases.resolve("c1", "mod-a", {"mod-a", "mod-b"}, 250) == CaseError::none,
          "case resolved with votes");
    check(cases.find("c1")->status == CaseStatus::resolved &&
              cases.find("c1")->resolved_at == 250,
          "resolution stamped");
    check(cases.appeal("c1", "mod-c", 300) == CaseError::none,
          "resolved case appeals");
    check(cases.find("c1")->status == CaseStatus::appealed, "appeal is a status");
    check(cases.close("c1", "mod-c", 400) == CaseError::none,
          "appealed case closes");
    check(cases.find("c1")->status == CaseStatus::closed, "closed is terminal");

    // Timeout: two hours return the case to Open, the key stays consumed.
    ModeratorKeyService keys("secret");
    auto key = keys.issue("mod-d", "shift", "nonce", "device", 1000);
    check(keys.claim(key.key.token, "r2", "device", 1000).ok(),
          "key spent on the open case");
    check(cases.claim("c2", "mod-d", key.key.key_hash, 1000) == CaseError::none,
          "c2 claimed");
    check(cases.tick(1000 + kClaimTimeoutSeconds - 1) == 0,
          "no timeout before two hours");
    check(cases.tick(1000 + kClaimTimeoutSeconds) == 1,
          "claim times out at two hours");
    check(cases.find("c2")->status == CaseStatus::open &&
              cases.find("c2")->claimed_by.empty(),
          "timeout returns the case to Open");
    auto replay = keys.claim(key.key.token, "r3", "device",
                             1000 + kClaimTimeoutSeconds);
    check(replay.error == KeyError::already_used, "timed-out key stays consumed");

    const auto& log = audit.entries();
    check(!log.empty() && log.back().action == "case.timeout",
          "timeout is audited");
    check(log.front().action == "case.open", "opening is audited");
    check(name(CaseStatus::voting) == "voting", "case status has a name");
    check(!studio_explanation(CaseError::not_owner).empty(),
          "case error has an explanation");
  }

  // MOD-07: one moderator cannot act; resolution needs two distinct votes.
  {
    using namespace poko::moderation;
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    check(cases.open_case("v1", {"r1"}, "game", 100) == CaseError::none,
          "case opens");
    check(cases.claim("v1", "mod-a", "hash", 200) == CaseError::none,
          "case claimed");
    check(cases.start_review("v1", "mod-a", 300) == CaseError::none,
          "review starts");
    check(cases.start_vote("v1", "mod-a", 400) == CaseError::none,
          "voting starts");
    check(cases.resolve("v1", "mod-a", {"mod-a"}, 500) ==
              CaseError::insufficient_votes,
          "one vote cannot act");
    check(cases.resolve("v1", "mod-a", {"mod-a", "mod-a"}, 510) ==
              CaseError::insufficient_votes,
          "a repeated vote is still one moderator");
    check(cases.resolve("v1", "mod-a", {}, 520) == CaseError::insufficient_votes,
          "no votes cannot act");
    check(cases.find("v1")->status == CaseStatus::voting,
          "refusal leaves the case in Voting");
    check(audit.entries().back().action != "case.resolve",
          "refusal writes no resolve row");
    check(cases.resolve("v1", "mod-a", {"mod-a", "mod-b"}, 600) == CaseError::none,
          "two distinct moderators resolve");
    check(cases.find("v1")->status == CaseStatus::resolved, "case resolved");
    check(name(CaseError::insufficient_votes) == "insufficient_votes",
          "vote error has a name");
    check(!studio_explanation(CaseError::insufficient_votes).empty(),
          "vote error has an explanation");
  }

  // MOD-03: the dashboard snapshot is never older than five seconds.
  {
    using namespace poko::moderation;
    int calls = 0;
    bool failing = false;
    std::vector<SessionHeartbeat> feed{
        {"game", "s1", "host", "eu", 4, true, 900}};
    LiveDashboard dashboard([&](std::vector<SessionHeartbeat>& out) {
      ++calls;
      if (failing) return false;
      out = feed;
      return true;
    });

    check(dashboard.view(100).error == DashboardError::stale,
          "empty dashboard is stale");
    auto first = dashboard.refresh(1000);
    check(first.ok() && first.sessions.size() == 1, "refresh loads games");
    check(dashboard.view(1005).ok(), "snapshot is fresh at five seconds");
    check(dashboard.view(1006).error == DashboardError::stale &&
              dashboard.view(1006).sessions.empty(),
          "snapshot is stale after five seconds");
    check(dashboard.refresh_count() == 1, "one poll so far");

    failing = true;
    auto failed = dashboard.refresh(2000);
    check(failed.error == DashboardError::source_failed,
          "failed poll names the source");
    check(dashboard.cached().fetched_at == 1000 &&
              dashboard.cached().sessions.size() == 1,
          "failed poll keeps the last snapshot");
    check(dashboard.view(1002).ok(), "kept snapshot stays fresh for its window");

    failing = false;
    feed.clear();
    check(dashboard.refresh(3000).ok() && dashboard.view(3000).sessions.empty(),
          "empty live feed is valid");
    check(calls == 3 && dashboard.refresh_count() == 3, "every refresh polls once");
    check(dashboard.view(3005).ok(), "empty snapshot is fresh at five seconds");
    check(dashboard.view(3006).error == DashboardError::stale,
          "empty snapshot goes stale after five seconds");

    check(name(DashboardError::stale) == "stale",
          "dashboard error has a name");
    check(!studio_explanation(DashboardError::source_failed).empty(),
          "dashboard error has an explanation");
  }

  // MOD-04: drill-down from live games to a session's characters and reports.
  {
    using namespace poko::moderation;
    DrilldownSource source;
    source.slots = {
        {"arcade", "s-arc-1", "community", "eu", "in_game", 10, "1.4.0", 1000},
        {"arcade", "s-arc-2", "donated", "us", "open", 6, "1.3.9", 990},
        {"arcade", "s-arc-old", "community", "eu", "open", 5, "1.3.8", 900},
        {"racing", "s-race-1", "community", "apac", "in_game", 3, "2.0.1", 1000},
    };
    source.characters = {
        {"s-arc-1", "p-2", "Nova", "alive", 12.5, 0.0, -4.0,
         "sword, 3 potions", 70},
        {"s-arc-1", "p-1", "Rune", "loading", 0.0, 0.0, 0.0,
         "starter pack", 0},
        {"s-arc-2", "p-3", "Kite", "alive", 1.0, 2.0, 3.0, "", 10},
    };
    source.reports = {
        {"r-2", "s-arc-1", "p-2", "high"},
        {"r-1", "s-arc-1", "", "low"},
        {"r-3", "s-arc-2", "p-3", "medium"},
    };
    bool failing = false;
    DrilldownModel model([&](DrilldownSource& out) {
      if (failing) return false;
      out = source;
      return true;
    });
    check(model.refresh(), "drill-down snapshot loads");
    auto played = model.games(1000);
    check(played.size() == 2, "two games online");
    check(played[0].game_id == "arcade" && played[0].slot_count == 2 &&
              played[0].player_count == 16,
          "arcade sums fresh slots only");
    check(played[1].game_id == "racing" && played[1].player_count == 3,
          "racing sums its slot");
    check(model.games(1051).size() == 2 &&
              model.games(1051)[0].slot_count == 1 &&
              model.games(1051)[0].player_count == 10,
          "slot older than sixty seconds leaves the games list");
    check(model.games(1061).empty(), "heartbeat timeout empties the list");

    auto fresh_slots = model.slots("arcade", 1000);
    check(fresh_slots.size() == 2 &&
              fresh_slots[0].session_id == "s-arc-1",
          "slots are sorted and fresh");
    check(model.slots("arcade", 1051).size() == 1,
          "stale slot is removed from the game");
    check(model.slots("racing", 1000).size() == 1 &&
              model.slots("racing", 1000)[0].version == "2.0.1",
          "slot carries source, region, state and version");

    auto opened = model.select("arcade", "s-arc-1", 1000);
    check(opened.ok() && opened.characters.size() == 2 &&
              opened.reports.size() == 2,
          "slot opens its characters and reports");
    check(opened.characters[0].player_id == "p-1" &&
              opened.characters[1].suspicion == 70,
          "characters are sorted and carry suspicion");
    check(opened.characters[1].inventory_summary == "sword, 3 potions" &&
              opened.characters[1].x == 12.5,
          "character carries inventory and position");

    auto stale = model.select("arcade", "s-arc-old", 1000);
    check(stale.error == DrillError::slot_stale && !stale.ok(),
          "slot older than sixty seconds is not selectable");
    check(model.select("arcade", "ghost", 1000).error ==
              DrillError::slot_not_found,
          "unknown session is not found");
    check(model.select("racing", "s-arc-1", 1000).error ==
              DrillError::slot_not_found,
          "session outside the game is not found");

    auto direct = model.open_session("s-arc-1", 1000);
    check(direct.ok() && direct.characters.size() == 2,
          "report sessionId jumps to characters");
    check(model.open_session("s-arc-1", 1061).error == DrillError::slot_stale,
          "direct entry respects the timeout");

    failing = true;
    check(!model.refresh(), "failed reload reports failure");
    check(model.games(1000).size() == 2, "failed reload keeps the snapshot");
    failing = false;

    check(name(DrillError::slot_stale) == "slot_stale",
          "drill-down error has a name");
    check(!studio_explanation(DrillError::slot_not_found).empty(),
          "drill-down error has an explanation");
  }

  // MOD-08: an appeal overturns through a balanced reversal transaction.
  {
    using namespace poko::moderation;
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    cases.open_case("case-8", {"r-1"}, "arcade", 100);
    cases.claim("case-8", "mod-a", "key-a", 200);
    cases.start_review("case-8", "mod-a", 300);
    cases.start_vote("case-8", "mod-a", 400);
    check(cases.resolve("case-8", "mod-a", {"mod-a", "mod-b"}, 500) ==
              CaseError::none,
          "case-8 resolves with two votes");

    AppealBook appeals(cases, audit);
    check(appeals.file("case-8", "p-1", "", 600) ==
              AppealError::empty_reason,
          "an appeal needs a reason code");
    check(appeals.file("case-8", "p-1", "REASON-APPEAL", 600) ==
              AppealError::none,
          "player files within thirty days");
    check(cases.find("case-8")->status == CaseStatus::appealed,
          "case reopens as appealed");
    check(appeals.file("case-8", "p-1", "REASON-APPEAL", 600) ==
              AppealError::already_appealed,
          "a case carries one appeal");

    check(appeals.assign("case-8", "mod-b", "key-b", 700) ==
              AppealError::voter_conflict,
          "an original voter cannot handle the appeal");
    check(appeals.assign("case-8", "mod-c", "key-a", 700) ==
              AppealError::reused_key,
          "the claim key cannot pay for the appeal");
    check(appeals.assign("case-8", "mod-c", "key-c", 700) ==
              AppealError::none,
          "a non-voter is assigned with a fresh key");

    check(appeals.overturn("case-8", {"mod-c"}, {}, {}, 800) ==
              AppealError::insufficient_votes,
          "one vote cannot overturn");
    check(appeals.overturn("case-8", {"mod-a", "mod-c"}, {}, {}, 800) ==
              AppealError::voter_conflict,
          "original voters cannot overturn their own case");
    check(appeals.overturn("case-8", {"mod-c", "mod-d"}, {},
                           {{"player:p-1", 250}}, 800) ==
              AppealError::unbalanced_reversal,
          "a one-sided reversal is rejected");
    check(appeals.overturn(
              "case-8", {"mod-c", "mod-d"}, {"ban-77"},
              {{"player:p-1", 250},
               {"asset:cid-9", 1},
               {"system:treasury", -251}},
              810) == AppealError::none,
          "two distinct non-voter votes overturn");
    check(cases.find("case-8")->status == CaseStatus::closed,
          "overturned case closes");
    const AppealRecord* reopened = appeals.find("case-8");
    check(reopened != nullptr && reopened->overturned &&
              reopened->votes.size() == 2,
          "appeal records the overturn votes");
    check(reopened->reversal.balanced() &&
              reopened->reversal.total() == 0,
          "overturn restores balances through one balanced transaction");
    check(reopened->reversal.lifted_bans.size() == 1 &&
              reopened->reversal.lifted_bans[0] == "ban-77",
          "overturn lifts the ban");
    check(!reopened->reversal.entries.empty() &&
              reopened->reversal.entries.back().account == "system:treasury" &&
              reopened->reversal.entries.back().amount == -251,
          "Pokoins return from void through the treasury");

    cases.open_case("case-9", {"r-9"}, "arcade", 900);
    cases.claim("case-9", "mod-a", "key-a9", 910);
    cases.start_review("case-9", "mod-a", 920);
    cases.start_vote("case-9", "mod-a", 930);
    check(cases.resolve("case-9", "mod-a", {"mod-a", "mod-b"}, 940) ==
              CaseError::none,
          "case-9 resolves");
    check(appeals.file("case-9", "p-9", "LATE",
                       940 + kAppealWindowSeconds + 1) ==
              AppealError::window_expired,
          "an appeal after thirty days is refused");

    cases.open_case("case-10", {"r-10"}, "racing", 2600000);
    cases.claim("case-10", "mod-a", "key-a10", 2600010);
    cases.start_review("case-10", "mod-a", 2600020);
    cases.start_vote("case-10", "mod-a", 2600030);
    check(cases.resolve("case-10", "mod-a", {"mod-a", "mod-b"}, 2600040) ==
              CaseError::none,
          "case-10 resolves");
    check(appeals.file("case-10", "p-10", "KEEP", 2600050) ==
              AppealError::none,
          "case-10 appeal is filed");
    check(appeals.uphold("case-10", 2600060) == AppealError::none,
          "upholding closes the appeal");
    const AppealRecord* upheld = appeals.find("case-10");
    check(upheld != nullptr && upheld->decided && !upheld->overturned &&
              cases.find("case-10")->status == CaseStatus::closed,
          "uphold keeps the action and closes the case");

    cases.open_case("case-11", {"r-11"}, "arcade", 2600070);
    check(appeals.file("case-11", "p-11", "EARLY", 2600080) ==
              AppealError::wrong_status,
          "an open case cannot be appealed");
    check(audit.entries().back().action == "case.open",
          "wrong-status appeal writes no audit row");

    check(name(AppealError::voter_conflict) == "voter_conflict",
          "appeal error has a name");
    check(!studio_explanation(AppealError::unbalanced_reversal).empty(),
          "appeal error has an explanation");
  }

  // MOD-09: weekly detector precision with dismiss reasons and retune flags.
  {
    using namespace poko::moderation;
    PrecisionTracker tracker;
    check(tracker.flag("", "c-x", 10) == PrecisionError::empty_detector,
          "a flag needs a detector");
    check(tracker.flag("chat", "", 10) == PrecisionError::empty_case,
          "a flag needs a case");
    check(tracker.flag("chat", "c-1", 100) == PrecisionError::none,
          "a detector flags a case");
    check(tracker.flag("chat", "c-1", 100) == PrecisionError::duplicate_case,
          "the same case is flagged once");
    tracker.flag("chat", "c-2", 200);
    tracker.flag("chat", "c-3", 300);
    tracker.flag("upload", "c-4", 400);
    tracker.flag("chat", "c-5", 500);
    tracker.flag("tiny", "c-6", 600);

    check(tracker.decide("ghost", DetectorOutcome::confirmed, "") ==
              PrecisionError::unknown_case,
          "an unknown case cannot be decided");
    check(tracker.decide("c-1", DetectorOutcome::pending, "") ==
              PrecisionError::invalid_outcome,
          "pending is not a decision");
    check(tracker.decide("c-2", DetectorOutcome::dismissed, "") ==
              PrecisionError::empty_reason,
          "a dismissal needs a reason");
    check(tracker.decide("c-1", DetectorOutcome::confirmed, "") ==
              PrecisionError::none,
          "a detection confirms");
    check(tracker.decide("c-1", DetectorOutcome::confirmed, "") ==
              PrecisionError::already_decided,
          "a case is decided once");
    tracker.decide("c-2", DetectorOutcome::dismissed, "benign");
    tracker.decide("c-3", DetectorOutcome::dismissed, "false-positive");
    tracker.decide("c-4", DetectorOutcome::confirmed, "");
    tracker.decide("c-6", DetectorOutcome::dismissed, "no-action");

    auto week = tracker.weekly(1000);
    check(week.size() == 3 && week[0].detector_id == "chat" &&
              week[1].detector_id == "tiny" &&
              week[2].detector_id == "upload",
          "the week lists each detector once, sorted");
    check(week[0].opened == 4 && week[0].confirmed == 1 &&
              week[0].dismissed == 2 && week[0].pending == 1,
          "chat counts decided and pending flags");
    check(week[0].precision() > 0.33 && week[0].precision() < 0.34,
          "chat precision is one over three");
    check(week[0].dismiss_reasons.size() == 2 &&
              week[0].dismiss_reasons.at("benign") == 1 &&
              week[0].dismiss_reasons.at("false-positive") == 1,
          "dismiss reasons are logged per detector");
    check(!week[0].below_floor(), "a small sample is never retuned");
    check(week[1].decided() == 1 && week[1].precision() == 0.0 &&
              !week[1].below_floor() &&
              week[1].suggested_action() == "keep",
          "one dismissal is below the minimum sample");
    check(week[2].confirmed == 1 && week[2].precision() == 1.0,
          "a clean detector keeps full precision");

    for (int i = 1; i <= 10; ++i) {
      const std::string case_id = "r-" + std::to_string(i);
      tracker.flag("report", case_id, 700000 + static_cast<std::uint64_t>(i));
    }
    for (int i = 1; i <= 9; ++i) {
      const std::string case_id = "r-" + std::to_string(i);
      tracker.decide(case_id, DetectorOutcome::dismissed, "no-action");
    }
    tracker.decide("r-10", DetectorOutcome::confirmed, "");

    auto next_week = tracker.weekly(700010);
    check(next_week.size() == 1 && next_week[0].detector_id == "report",
          "the next week holds only its own flags");
    check(next_week[0].decided() == 10 && next_week[0].confirmed == 1 &&
              next_week[0].dismissed == 9,
          "report precision is one over ten");
    check(next_week[0].precision() > 0.09 && next_week[0].precision() < 0.11,
          "report precision is one over ten in the ratio");
    check(next_week[0].below_floor() &&
              next_week[0].suggested_action() == "retune",
          "a mostly-dismissed detector is flagged for retuning");
    check(next_week[0].dismiss_reasons.at("no-action") == 9,
          "weekly dismiss reasons aggregate");

    auto all_time = tracker.all();
    check(all_time.size() == 4 && all_time[3].detector_id == "upload",
          "all-time rows cover every detector");

    check(name(PrecisionError::empty_reason) == "empty_reason",
          "precision error has a name");
    check(!studio_explanation(PrecisionError::invalid_outcome).empty(),
          "precision error has an explanation");
  }

  // ECO-01: every transaction balances and the ledger sums to zero.
  {
    using namespace poko::economy;
    Ledger ledger;
    const Account alice = player_account("alice");
    const Account mint = system_account("mint");
    Transaction grant = make_weekly_grant("alice", 1000, "2026-W49", 100);
    check(grant.tx_id == "grant:alice:2026-W49" &&
              grant.idem_key == "weekly_grant:alice:2026-W49",
          "weekly grant carries id and idempotency key");
    check(ledger.post(grant) == LedgerError::none, "a balanced grant posts");
    check(ledger.balance(account_name(alice)) == 1500,
          "R of 1.0 mints 1500 to the player");
    check(ledger.balance(account_name(mint)) == -1500,
          "the mint account funds the grant");
    check(ledger.total() == 0, "the ledger sums to zero");
    check(ledger.verify(grant.tx_id), "the transaction verifies");

    check(round_ratio(1500, 507, 1000) == 761, "ratio rounds half up");
    check(round_ratio(1500, 500, 1000) == 750, "half of 1500 is 750");
    check(round_ratio(1001, 15, 100) == 150, "fifteen percent rounds up");

    Transaction half = make_weekly_grant("bob", 500, "2026-W49", 110);
    check(ledger.post(half) == LedgerError::none, "a half-rate grant posts");
    check(ledger.balance(account_name(player_account("bob"))) == 750,
          "R of 0.5 mints 750");

    Transaction skewed = make_weekly_grant("eve", 900, "2026-W50", 120);
    skewed.rows[1].delta -= 1;
    check(ledger.post(skewed) == LedgerError::unbalanced,
          "an unbalanced transaction is rejected");
    check(ledger.size() == 2, "a rejected transaction is not stored");

    Transaction one_row;
    one_row.tx_id = "thin:1";
    one_row.rows = {{account_name(alice), AccountType::player, 0}};
    check(ledger.post(one_row) == LedgerError::empty_tx,
          "a one-row transaction is rejected");

    Transaction no_id = make_weekly_grant("cara", 1000, "2026-W49", 130);
    no_id.tx_id.clear();
    check(ledger.post(no_id) == LedgerError::missing_tx_id,
          "a transaction needs an id");

    Transaction bad_currency = make_weekly_grant("dan", 1000, "2026-W49", 140);
    bad_currency.currency = "gems";
    check(ledger.post(bad_currency) == LedgerError::wrong_currency,
          "only pokoins and shares live in the ledger");

    check(ledger.post(grant) == LedgerError::duplicate_tx,
          "a transaction id cannot be reused");

    Transaction payout = make_play_payout("studio-1", 5, "s-1", "0", 150);
    check(ledger.post(payout) == LedgerError::none, "a play payout posts");
    check(ledger.balance(account_name(developer_account("studio-1"))) == 5,
          "a play payout stays whole with the developer");
    check(ledger.balance(account_name(mint)) == -2255,
          "the mint funds payouts too");
    check(ledger.total() == 0, "the ledger still sums to zero");
    check(ledger.verify("grant:bob:2026-W49"),
          "verify accepts a posted transaction");
    check(!ledger.verify("grant:nobody:2026-W49"),
          "an unposted transaction does not verify");

    check(name(AccountType::void_account) == "void",
          "the void account has a name");
    check(name(LedgerError::unbalanced) == "unbalanced",
          "ledger error has a name");
    check(!studio_explanation(LedgerError::unbalanced).empty(),
          "ledger error has an explanation");
  }

  // ECO-02: idempotency keys, materialized balances, reconcile and rebuild.
  {
    using namespace poko::economy;
    Ledger ledger;
    IdempotentLedger book(ledger);
    const std::string alice = account_name(player_account("alice"));
    const Transaction grant = make_weekly_grant("alice", 1000, "2026-W49", 200);

    check(book.post_once(grant) == PostResult::applied,
          "a first grant applies once");
    check(book.post_once(grant) == PostResult::duplicate,
          "a retried grant is a duplicate");
    check(ledger.size() == 1 && book.applied() == 1,
          "a duplicate never reaches the ledger");
    check(book.balance(alice) == 1500,
          "the materialized balance holds the full grant");
    check(book.reconcile().clean(), "materialized balances reconcile");
    check(book.reconcile().checked_accounts == 2,
          "reconcile covers both accounts");
    check(book.balance("player:nobody") == 0, "an unknown balance is zero");

    Transaction broken = make_weekly_grant("bob", 1000, "2026-W49", 210);
    broken.rows[1].delta -= 1;
    check(book.post_once(broken) == PostResult::rejected,
          "an unbalanced grant is rejected");
    check(ledger.size() == 1, "a rejected grant never reaches the ledger");
    Transaction retried = make_weekly_grant("bob", 1000, "2026-W49", 211);
    check(book.post_once(retried) == PostResult::applied,
          "a rejected key is not burned and can be retried");
    check(book.balance(account_name(player_account("bob"))) == 1500,
          "the retried grant materializes");

    Transaction stray = make_weekly_grant("cara", 1000, "2026-W49", 220);
    check(ledger.post(stray) == LedgerError::none,
          "a transaction can bypass the idempotent wrapper");
    const ReconcileReport drift = book.reconcile();
    check(!drift.clean() && drift.mismatched_accounts.size() == 2,
          "reconcile finds the unmirrored accounts");
    const ReconcileReport repaired = book.rebuild();
    check(repaired.mismatched_accounts.size() == 2,
          "rebuild reports what it repaired");
    check(book.reconcile().clean(), "rebuild restores a clean cache");
    check(book.balance(alice) == 1500, "rebuild keeps applied balances");

    check(weekly_grant_key("alice", "2026-W49") ==
              "weekly_grant:alice:2026-W49",
          "the weekly grant key names user and week");
    check(play_payout_key("s-1", "0") == "play_payout:s-1:0",
          "the payout key names session and bucket");
    check(asset_buy_key("order-7") == "asset_buy:order-7",
          "the order key names the order");
    check(name(PostResult::duplicate) == "duplicate",
          "post result has a name");
  }

  // ECO-04: seller tax, rent and refund tax burn to void.
  {
    using namespace poko::economy;
    check(split_tax(100).kept == 85 && split_tax(100).tax == 15,
          "the tax split keeps 85% and burns 15%");
    check(split_tax(99).kept + split_tax(99).tax == 99,
          "the tax takes the rounding remainder");
    check(split_tax(99).kept == 84, "an odd price rounds the kept share");
    check(split_tax(0).tax == 0, "a free price has no tax");

    Ledger ledger;
    const Transaction buy = make_asset_buy("buyer", "dev", 100, "o-1", 10);
    check(buy.idem_key == asset_buy_key("o-1"),
          "the asset buy is keyed by order");
    check(ledger.post(buy) == LedgerError::none, "an asset buy posts");
    check(ledger.balance("void") == 15, "the asset tax lands in void");
    check(ledger.balance(account_name(developer_account("dev"))) == 85,
          "the developer keeps 85%");
    check(ledger.balance(account_name(player_account("buyer"))) == -100,
          "the buyer pays the full price");

    check(ledger.post(make_share_sell("seller", "buyer2", 99, "t-1", 11)) ==
              LedgerError::none,
          "a share sale posts");
    check(ledger.balance("void") == 30, "the share tax lands in void");
    check(ledger.balance(account_name(player_account("seller"))) == 84,
          "the seller keeps the rounded 85%");

    check(ledger.post(make_server_rent("dev", 50, "srv-1", "2026-W49", 12)) ==
              LedgerError::none,
          "server rent posts");
    check(ledger.balance("void") == 80, "rent is burned in full");

    check(ledger.post(make_share_refund("holder", 200, "game-1", 13)) ==
              LedgerError::none,
          "a delisting refund posts");
    check(ledger.balance("void") == 110, "the refund tax lands in void");
    check(ledger.balance(account_name(player_account("holder"))) == 170,
          "the holder gets last price minus 15%");

    check(ledger.total() == 0, "sinks keep the ledger conserved");
    check(ledger.post(make_asset_buy("buyer", "dev", 0, "o-0", 14)) ==
              LedgerError::missing_tx_id,
          "a free asset buy is refused");
    check(ledger.post(make_server_rent("dev", -5, "srv-2", "2026-W49", 15)) ==
              LedgerError::missing_tx_id,
          "a negative rent is refused");
  }

  // ECO-05: the weekly rate R from velocity, Gini and sink share.
  {
    using namespace poko::economy;
    RateInputs neutral;
    neutral.minted_7d = 1000;
    neutral.spent_7d = 250;
    neutral.to_void_7d = 600;
    const RateQuote at_target = compute_rate(neutral);
    check(at_target.rate == 1.0 && at_target.raw == 1.0,
          "target inputs yield R = 1.000");
    check(at_target.grant_pokoins() == 1500 &&
              at_target.grant_rate_milli() == 1000,
          "R = 1 grants the full 1500");

    RateInputs spending = neutral;
    spending.spent_7d = 500;
    check(compute_rate(spending).rate == 0.9,
          "spending above target lowers R");

    RateInputs hoarding = neutral;
    hoarding.spent_7d = 0;
    check(compute_rate(hoarding).rate == 1.1,
          "hoarding raises R");

    RateInputs unequal = neutral;
    unequal.gini = 0.8;
    check(compute_rate(unequal).rate == 0.925,
          "concentration lowers R");

    RateInputs no_sink = neutral;
    no_sink.to_void_7d = 0;
    check(compute_rate(no_sink).rate == 0.82,
          "a weak sink lowers R");

    RateInputs quiet;
    check(compute_rate(quiet).rate == 1.0,
          "a week with no mint stays neutral");

    RateInputs flood = neutral;
    flood.spent_7d = 10'000;
    flood.gini = 1.0;
    flood.to_void_7d = 0;
    check(compute_rate(flood).rate == 0.5,
          "R never falls below the floor");

    RateInputs precise = neutral;
    precise.gini = 0.5551;
    const RateQuote rounded = compute_rate(precise);
    check(rounded.rate == 0.998, "R rounds to three decimals");
    check(rounded.grant_rate_milli() == 998,
          "the millis form matches the rounded rate");

    RateInputs near_cap = neutral;
    near_cap.supply = 95'000'000;
    const RateQuote capped = compute_rate(near_cap);
    check(capped.near_cap && capped.rate == 0.5,
          "at 95% of the cap R is forced to the floor");
    check(capped.sink_discount_percent == 10 && capped.grant_pokoins() == 750,
          "near the cap sinks are discounted 10%");

    RateInputs under_cap = neutral;
    under_cap.supply = 94'999'999;
    check(!compute_rate(under_cap).near_cap,
          "below the mark the cap does not bite");

    {
      // H4: the audit JSON is defined in the classic locale. Install a
      // comma-decimal global locale (no system locale needed) and the
      // published line must be byte-identical.
      struct CommaDecimal : std::numpunct<char> {
        char do_decimal_point() const override { return ','; }
      };
      const std::string baseline = audit_json(at_target, "2026-W49");
      const std::locale previous =
          std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
      const std::string localized = audit_json(at_target, "2026-W49");
      std::locale::global(previous);
      check(localized == baseline, "H4: a comma-decimal global locale does not change the audit JSON");
    }
    const std::string week = audit_json(at_target, "2026-W49");
    check(week.find("\"iso_week\":\"2026-W49\"") != std::string::npos &&
              week.find("\"rate\":1.000") != std::string::npos &&
              week.find("\"near_cap\":false") != std::string::npos,
          "the audit line carries the week, rate and inputs");
    check(audit_json(capped, "2026-W49").find("\"grant_pokoins\":750") !=
              std::string::npos,
          "the audit line carries the near-cap grant");
  }

  // MOD-08 / ECO-02: an overturn posts a real balanced ledger transaction.
  {
    using namespace poko::moderation;
    using namespace poko::economy;
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    cases.open_case("case-9", {"r-1"}, "arcade", 100);
    cases.claim("case-9", "mod-a", "key-a", 200);
    cases.start_review("case-9", "mod-a", 300);
    cases.start_vote("case-9", "mod-a", 400);
    check(cases.resolve("case-9", "mod-a", {"mod-a", "mod-b"}, 500) ==
              CaseError::none,
          "case-9 resolves");

    Ledger ledger;
    AppealBook appeals(cases, audit, &ledger);
    check(appeals.file("case-9", "p-1", "REASON-RESTORE", 600) ==
              AppealError::none,
          "the player appeals case-9");
    check(appeals.assign("case-9", "mod-c", "key-c", 700) == AppealError::none,
          "a non-voter handles the appeal");
    check(appeals.overturn(
              "case-9", {"mod-c", "mod-d"}, {},
              {{"player:p-1", 250},
               {"asset:cid-9", 1},
               {"system:treasury", -251}},
              800) == AppealError::unbalanced_reversal,
          "a mixed-currency reversal is refused per currency");
    check(cases.find("case-9")->status == CaseStatus::appealed,
          "a refused reversal leaves the case open");
    check(ledger.size() == 0, "a refused reversal posts nothing");

    check(appeals.overturn("case-9", {"mod-c", "mod-d"}, {"ban-9"},
                           {{"player:p-1", 250},
                            {"void", -100},
                            {"system:treasury", -150}},
                           810) == AppealError::none,
          "a balanced reversal overturns and posts");
    check(ledger.size() == 1, "the overturn posts one transaction");
    check(ledger.transactions().front().type == TxType::reversal &&
              ledger.transactions().front().tx_id == "reversal:case-9",
          "the transaction is a case-keyed reversal");
    check(ledger.balance("player:p-1") == 250,
          "the player's Pokoins return");
    check(ledger.balance("void") == -100,
          "void gives back the burned share");
    check(ledger.balance("system:treasury") == -150,
          "the treasury funds the rest");
    check(ledger.total() == 0, "the reversal is conserved");
    check(appeals.overturn("case-9", {"mod-c", "mod-d"}, {}, {}, 820) ==
              AppealError::already_decided,
          "an overturned case cannot post twice");
    check(ledger.size() == 1, "no second reversal transaction");
    check(name(AppealError::reversal_rejected) == "reversal_rejected",
          "reversal rejection has a name");
  }

  // EXC-01: the share ledger is append-only and conserved per game.
  {
    using namespace poko::economy;
    ShareLedger shares;
    const ShareTransaction mint =
        make_share_mint("g-1", "player:p-1", 100, 10, "m-1", 1);
    check(mint.game_id == "g-1" && mint.price == 10,
          "the mint records game and price");
    check(shares.post(mint) == ShareError::none, "a mint posts");
    check(shares.balance("g-1", "player:p-1") == 100,
          "the holder receives the shares");
    check(shares.balance("g-1", float_account("g-1")) == -100,
          "the game float issues them");
    check(shares.game_total("g-1") == 0, "the game stays conserved");
    check(shares.verify("share_mint:m-1"), "the posted mint verifies");

    check(shares.post(make_share_transfer("g-1", "player:p-1", "player:p-2",
                                          40, 12, "t-1", 2)) ==
              ShareError::none,
          "a transfer posts");
    check(shares.balance("g-1", "player:p-1") == 60 &&
              shares.balance("g-1", "player:p-2") == 40,
          "both holders see the transfer");
    check(shares.game_total("g-1") == 0, "a transfer preserves the game");

    check(shares.post(mint) == ShareError::duplicate_tx,
          "the same transaction id cannot post twice");

    ShareTransaction doubled = make_share_transfer(
        "g-1", "player:p-1", "player:p-2", 10, 12, "t-2", 3);
    doubled.rows.push_back({"player:p-1", -10});
    check(shares.post(doubled) == ShareError::duplicate_account,
          "one account cannot appear twice");

    ShareTransaction unbalanced =
        make_share_transfer("g-1", "player:p-1", "player:p-2", 10, 12, "t-3", 4);
    unbalanced.rows[1].delta = 9;
    check(shares.post(unbalanced) == ShareError::unbalanced,
          "unbalanced share rows are refused");
    check(shares.size() == 2, "refused transactions never land");

    check(shares.post(make_share_transfer("g-1", "player:p-1", "player:p-2",
                                          0, 12, "t-4", 5)) ==
              ShareError::missing_tx_id,
          "a zero-count transfer is refused");

    check(shares.post(make_share_mint("g-2", "player:p-1", 7, 3, "m-2", 6)) ==
              ShareError::none,
          "a second game mints independently");
    check(shares.balance("g-2", "player:p-1") == 7,
          "balances are scoped to the game");
    check(shares.balance("g-1", "player:p-1") == 60,
          "another game does not move this balance");
    check(shares.game_total("g-2") == 0, "the second game is conserved");
    check(name(ShareError::unbalanced) == "unbalanced",
          "share errors have names");
    check(!studio_explanation(ShareError::duplicate_tx).empty(),
          "share errors have studio explanations");
  }

  // IDN-05: shared devices and payment paths cluster accounts for review.
  {
    using namespace poko::identity;
    DeviceGraph graph;
    graph.link("acc-1", "fp-aa", LinkKind::device);
    graph.link("acc-2", "fp-aa", LinkKind::device);
    graph.link("acc-3", "fp-bb", LinkKind::device);
    graph.ban("acc-1");

    const ClusterReport report = graph.inspect("acc-2");
    check(report.flagged, "a banned device cluster is flagged");
    check(report.banned_accounts == std::vector<std::string>{"acc-1"},
          "the report names the banned account");
    check((report.accounts ==
           std::vector<std::string>{"acc-1", "acc-2"}),
          "the report lists the whole cluster");
    check(report.cluster_id == "cluster:acc-1",
          "the cluster id is the smallest account");
    check(graph.cluster_id("acc-1") == graph.cluster_id("acc-2"),
          "both accounts share the cluster id");
    check(!graph.is_banned("acc-2"),
          "the graph never bans on its own");
    check(!graph.inspect("acc-3").flagged,
          "an unlinked device stays clear");

    graph.link("acc-2", "card-77", LinkKind::payment);
    graph.link("acc-4", "card-77", LinkKind::payment);
    check(graph.inspect("acc-4").flagged,
          "a shared payment path flags too");
    check((graph.inspect("acc-4").accounts ==
           std::vector<std::string>{"acc-1", "acc-2", "acc-4"}),
          "device and payment links merge into one cluster");

    graph.link("acc-3", "card-99", LinkKind::payment);
    graph.link("acc-5", "card-99", LinkKind::payment);
    graph.ban("acc-5");
    const std::vector<ClusterReport> flagged = graph.flagged_clusters();
    check(flagged.size() == 2, "each flagged cluster is reported once");
    check(flagged.front().cluster_id < flagged.back().cluster_id,
          "flagged clusters sort by id");

    DeviceGraph empty;
    check(!empty.inspect("ghost").flagged &&
              empty.inspect("ghost").cluster_id == "cluster:ghost",
          "an unknown account inspects clean");
    empty.ban("lone");
    check(!empty.inspect("lone").flagged,
          "a lone banned account is not an evasion cluster");
  }

  // EXC-02: the bonding curve prices shares from the issued supply.
  {
    using namespace poko::economy;
    check(share_price(0) == 2, "P(0) is 2 Pokoins");
    check(share_price(4000) == 8, "P(4000) is 8 Pokoins");
    check(share_price(2000) == 5, "4.5 rounds half-up to 5");
    check(share_price(1000) == 3, "3.125 rounds down to 3");
    check(share_price(-1) == 0 && share_price(10001) == 0,
          "prices outside the supply range are refused");

    check(buy_cost(0, 2) == 4, "two shares at the base cost 4");
    const CurveQuote buy = quote_buy(0, 2);
    check(buy.valid && buy.gross == 4 && buy.tax == 0 && buy.net == 4,
          "a buy pays the curve price without tax");
    check(!quote_buy(9999, 2).valid,
          "a buy past the 10,000 supply is refused");
    check(buy_cost(9999, 1) == 24, "the last share keeps its curve price");

    check(sell_proceeds(4000, 1) == 8, "selling walks one step down");
    const CurveQuote sell = quote_sell(4000, 1);
    check(sell.valid && sell.gross == 8 && sell.tax == 1 && sell.net == 7,
          "a sale pays the 15% seller tax");
    check(!quote_sell(0, 1).valid, "there is nothing to sell at zero supply");
    check(!quote_sell(10, 11).valid, "cannot sell more than is issued");
  }

  // EXC-03: a buy posts to both ledgers or neither.
  {
    using namespace poko::economy;
    Ledger pokoins;
    ShareLedger shares;
    ShareExchange exchange(pokoins, shares);

    Transaction funding;
    funding.tx_id = "fund-buyer";
    funding.type = TxType::weekly_grant;
    funding.rows = {{"player:buyer", AccountType::player, 10},
                    {"system:mint", AccountType::system, -10}};
    check(pokoins.post(funding) == LedgerError::none, "the buyer is funded");

    BuyFill fill;
    check(exchange.buy("buyer", "g-3", 2, "o-1", 5, fill) ==
              OrderError::none,
          "a primary buy fills");
    check(fill.shares == 2 && fill.gross == 4 && fill.tax == 1 &&
              fill.net == 3,
          "the fill reports shares, gross, tax and developer net");
    check(pokoins.balance("player:buyer") == 6,
          "the buyer pays the curve price");
    check(pokoins.balance(account_name(developer_account("g-3"))) == 3,
          "the developer keeps 85%");
    check(pokoins.balance("void") == 1, "void takes the 15% tax");
    check(shares.balance("g-3", "player:buyer") == 2,
          "the buyer holds the shares");
    check(shares.game_total("g-3") == 0, "the share side is conserved");
    check(pokoins.total() == 0 && shares.size() == 1,
          "the dual post leaves no orphan");

    const std::size_t pokoin_count = pokoins.size();
    check(exchange.buy("buyer", "g-3", 2, "o-1", 6, fill) ==
              OrderError::duplicate,
          "a repeated order id is refused");
    check(pokoins.size() == pokoin_count && shares.size() == 1,
          "a refused order posts nothing");

    check(exchange.buy("unfunded", "g-3", 1, "o-2", 7, fill) ==
              OrderError::insufficient_balance,
          "an unfunded buyer is refused");
    check(pokoins.size() == pokoin_count && shares.size() == 1,
          "an unfunded order leaves both ledgers untouched");

    check(shares.post(make_share_mint("g-3", "player:whale", 9998, 20,
                                      "m-9998", 8)) == ShareError::none,
          "the rest of the supply is issued");
    check(exchange.buy("buyer", "g-3", 1, "o-3", 9, fill) ==
              OrderError::supply_exhausted,
          "a buy past the supply cap is refused");
    check(fill.shares == 0, "a refused fill reports nothing");

    check(exchange.buy("buyer", "g-3", 0, "o-4", 10, fill) ==
              OrderError::invalid_order,
          "a zero-share order is invalid");
    check(name(OrderError::duplicate) == "duplicate",
          "order errors have names");
  }

  // G14: 100 traders against the dual ledgers — every order posts both sides
  // or nothing, conservation holds after every one, and refused orders leave
  // no trace.
  {
    using namespace poko::economy;
    Ledger pokoins;
    ShareLedger shares;
    ShareExchange exchange(pokoins, shares);

    constexpr int kTraders = 100;
    constexpr std::int64_t kStake = 1'000;
    for (int i = 0; i < kTraders; ++i) {
      Transaction funding;
      funding.tx_id = "g14-fund-" + std::to_string(i);
      funding.type = TxType::weekly_grant;
      funding.rows = {{"player:t" + std::to_string(i), AccountType::player, kStake},
                      {"system:mint", AccountType::system, -kStake}};
      check(pokoins.post(funding) == LedgerError::none, "a trader is funded");
    }

    std::int64_t issued_shares = 0;
    std::int64_t total_net = 0;
    std::int64_t total_tax = 0;
    int filled = 0;
    for (int i = 0; i < kTraders; ++i) {
      const std::string id = "t" + std::to_string(i);
      const std::string order = "g14-" + id;
      const std::int64_t count = static_cast<std::int64_t>(i % 12) + 1;
      BuyFill fill;
      if (exchange.buy(id, "g-14", count, order, 100 + static_cast<std::uint64_t>(i),
                       fill) == OrderError::none) {
        ++filled;
        issued_shares += fill.shares;
        total_net += fill.net;
        total_tax += fill.tax;
        check(fill.gross == fill.net + fill.tax, "a fill's gross splits fully");
        check(pokoins.total() == 0, "pokoins conserve after every order");
        check(shares.game_total("g-14") == 0,
              "shares conserve after every order");
        check(shares.balance("g-14", float_account("g-14")) == -issued_shares,
              "the float holds exactly the issued shares");
        // Dual record, no orphan: both sides exist for this order id.
        check(pokoins.verify("exchange_buy:" + order) &&
                  shares.verify("share_mint:" + order),
              "a filled order posts both ledgers");
        check(shares.balance("g-14", "player:" + id) == fill.shares,
              "the trader holds exactly what the fill minted");
        check(pokoins.balance("player:" + id) <= kStake,
              "the trader never goes negative");
      }
    }
    check(filled == kTraders, "all 100 traders fill");

    // Refused orders leave both ledgers untouched.
    const std::size_t pokoin_count = pokoins.size();
    const std::size_t share_count = shares.size();
    BuyFill fill;
    check(exchange.buy("ghost", "g-14", 1, "g14-ghost", 500, fill) ==
              OrderError::insufficient_balance,
          "an unfunded trader is refused");
    check(exchange.buy("t0", "g-14", 1, "g14-t0", 501, fill) == OrderError::duplicate,
          "a replayed order id is refused");
    check(exchange.buy("t1", "g-14", 10'000, "g14-cap", 502, fill) ==
              OrderError::supply_exhausted,
          "an order past the float cap is refused");
    check(pokoins.size() == pokoin_count && shares.size() == share_count,
          "refused orders post nothing");

    // Every minted share is held by exactly one of the 100 traders.
    std::int64_t held = 0;
    for (int i = 0; i < kTraders; ++i) {
      held += shares.balance("g-14", "player:t" + std::to_string(i));
    }
    check(held == issued_shares, "no share is lost between float and holders");

    // The pokoin side: developer keeps the sum of nets, void the sum of tax.
    check(pokoins.balance(account_name(developer_account("g-14"))) == total_net,
          "the developer holds exactly the 85% net");
    check(pokoins.balance("void") == total_tax, "void holds exactly the 15% tax");
    std::int64_t remaining = 0;
    for (int i = 0; i < kTraders; ++i) {
      remaining += pokoins.balance("player:t" + std::to_string(i));
    }
    check(total_net + total_tax + remaining == kStake * kTraders,
          "every spent Pokoin is in developer or void");
  }

  // GAME-09: a holder lists shares on the secondary exchange. Listing escrows
  // the shares, a whole-listing fill pays the 85/15 split and delivers them,
  // and a cancel returns the escrow.
  {
    using namespace poko::economy;
    Ledger pokoins;
    ShareLedger shares;
    ShareExchange exchange(pokoins, shares);

    check(shares.post(make_share_mint("g-9", "player:seller", 40, 10, "m-9",
                                      1)) == ShareError::none,
          "the seller holds 40 shares");
    Transaction funding;
    funding.tx_id = "game09-fund";
    funding.type = TxType::weekly_grant;
    funding.rows = {{"player:buyer", AccountType::player, 100},
                    {"system:mint", AccountType::system, -100}};
    check(pokoins.post(funding) == LedgerError::none, "the buyer is funded");

    check(exchange.list("seller", "g-9", 10, 4, "L1", 10) == OrderError::none,
          "a holder lists 10 shares at 4 each");
    check(shares.balance("g-9", "player:seller") == 30,
          "listing escrows the shares out of the seller");
    check(shares.balance("g-9", "escrow:L1") == 10,
          "escrow holds exactly the listed shares");
    check(exchange.listings().size() == 1 && exchange.listings()[0].active,
          "the listing is recorded and active");
    check(shares.game_total("g-9") == 0, "escrow keeps the share side conserved");

    check(exchange.list("seller", "g-9", 31, 4, "L2", 11) ==
              OrderError::insufficient_balance,
          "a listing past the holder's balance is refused");
    check(exchange.list("seller", "g-9", 1, 4, "L1", 12) ==
              OrderError::duplicate,
          "a repeated listing id is refused");
    check(exchange.list("seller", "g-9", 0, 4, "L3", 13) ==
              OrderError::invalid_order,
          "a zero-share listing is invalid");
    check(exchange.list("seller", "g-9", 1, 0, "L3", 14) ==
              OrderError::invalid_order,
          "a zero-price listing is invalid");
    check(exchange.listings().size() == 1, "refused listings are not recorded");

    SellFill sold;
    check(exchange.fill("L1", "buyer", 20, sold) == OrderError::none,
          "the listing fills");
    check(sold.shares == 10 && sold.gross == 40 && sold.tax == 6 &&
              sold.net == 34,
          "a 40 gross splits into 34 net and 6 tax");
    check(pokoins.balance("player:buyer") == 60, "the buyer pays the gross");
    check(pokoins.balance("player:seller") == 34, "the seller keeps 85%");
    check(pokoins.balance("void") == 6, "void takes the 15% tax");
    check(shares.balance("g-9", "player:buyer") == 10,
          "escrow delivers the shares to the buyer");
    check(shares.balance("g-9", "escrow:L1") == 0,
          "a filled listing leaves the escrow empty");
    check(!exchange.listings()[0].active, "a filled listing is closed");
    check(pokoins.total() == 0 && shares.game_total("g-9") == 0,
          "the fill conserves both ledgers");

    const std::size_t pokoin_count = pokoins.size();
    const std::size_t share_count = shares.size();
    SellFill again;
    check(exchange.fill("L1", "buyer", 21, again) == OrderError::invalid_order,
          "a filled listing cannot fill twice");
    check(exchange.fill("ghost", "buyer", 22, again) ==
              OrderError::invalid_order,
          "an unknown listing is refused");
    check(exchange.cancel("L1", 23) == OrderError::invalid_order,
          "a closed listing cannot cancel");
    check(again.shares == 0 && again.gross == 0,
          "a refused fill reports nothing");
    check(pokoins.size() == pokoin_count && shares.size() == share_count,
          "refused fills post nothing");

    check(exchange.list("seller", "g-9", 5, 2, "L4", 24) == OrderError::none,
          "a second listing opens");
    check(exchange.fill("L4", "seller", 25, again) == OrderError::invalid_order,
          "a holder cannot buy their own listing");

    check(exchange.list("seller", "g-9", 5, 100, "L5", 26) == OrderError::none,
          "an expensive listing opens");
    check(exchange.fill("L5", "buyer", 27, again) ==
              OrderError::insufficient_balance,
          "a buyer short of the gross is refused");
    check(pokoins.balance("player:buyer") == 60 &&
              shares.balance("g-9", "escrow:L5") == 5,
          "a refused fill moves neither Pokoins nor shares");

    check(exchange.cancel("L4", 28) == OrderError::none,
          "the holder cancels a listing");
    check(shares.balance("g-9", "player:seller") == 25,
          "cancel returns the escrowed shares");
    check(shares.balance("g-9", "escrow:L4") == 0,
          "a cancelled escrow is empty");
    check(exchange.listings()[1].active == false,
          "a cancelled listing is closed");
    check(shares.game_total("g-9") == 0, "cancel keeps the share side conserved");
  }

  // GAME-08 / C1: Pokoins buy cosmetics only, and a purchase moves Pokoins
  // only through the ledger as a balanced asset_buy. A refused purchase posts
  // nothing, and a clean buy conserves the ledger.
  {
    using namespace poko::economy;
    check(kMaxCosmeticPower == 0, "cosmetics carry no power");
    Ledger pokoins;
    IdempotentLedger ledger(pokoins);
    Transaction funding;
    funding.tx_id = "cos-fund";
    funding.type = TxType::weekly_grant;
    funding.rows = {{"player:buyer", AccountType::player, 500},
                    {"system:mint", AccountType::system, -500}};
    check(ledger.post_once(funding) == PostResult::applied,
          "the buyer is funded");
    check(wallet_balance(ledger, "buyer") == 500,
          "the wallet is derived from the ledger");

    ShopItem hat;
    hat.id = "straw_hat";
    hat.kind = ItemKind::cosmetic;
    hat.price_pokoins = 200;
    hat.developer_id = "dev";
    const PurchaseResult bought =
        buy_cosmetic(hat, ledger, "buyer", "o1", 1, false);
    check(bought.ok() && bought.owned, "a cosmetic is bought");
    check(bought.balance == 300 && wallet_balance(ledger, "buyer") == 300,
          "the price is debited exactly once");
    check(ledger.balance("developer:dev") == 170, "the developer keeps 85%");
    check(ledger.balance("void") == 30, "void takes the 15% tax");
    check(pokoins.total() == 0, "a cosmetic purchase conserves the ledger");

    const PurchaseResult again =
        buy_cosmetic(hat, ledger, "buyer", "o1", 1, false);
    check(again.error == PurchaseError::duplicate_order,
          "the same order id cannot debit twice");
    check(wallet_balance(ledger, "buyer") == 300,
          "a duplicate order moves nothing");

    ShopItem sword;
    sword.id = "golden_sword";
    sword.kind = ItemKind::gameplay;
    sword.price_pokoins = 100;
    sword.power_bonus = 5;
    sword.developer_id = "dev";
    check(buy_cosmetic(sword, ledger, "buyer", "o2", 2, false).error ==
              PurchaseError::not_cosmetic,
          "a gameplay item cannot be bought");
    check(wallet_balance(ledger, "buyer") == 300,
          "a refused purchase moves no Pokoins");

    ShopItem sneaky;
    sneaky.id = "sneaky_hat";
    sneaky.kind = ItemKind::cosmetic;
    sneaky.price_pokoins = 100;
    sneaky.power_bonus = 1;
    sneaky.developer_id = "dev";
    check(buy_cosmetic(sneaky, ledger, "buyer", "o3", 3, false).error ==
              PurchaseError::grants_power,
          "a cosmetic may not grant power");

    ShopItem free_hat;
    free_hat.id = "free_hat";
    free_hat.kind = ItemKind::cosmetic;
    free_hat.price_pokoins = 0;
    free_hat.developer_id = "dev";
    check(buy_cosmetic(free_hat, ledger, "buyer", "o4", 4, false).error ==
              PurchaseError::bad_price,
          "a cosmetic needs a positive price");
    check(buy_cosmetic(hat, ledger, "buyer", "o5", 5, true).error ==
              PurchaseError::already_owned,
          "an owned cosmetic is not bought twice");

    ShopItem nodev;
    nodev.id = "nodev_hat";
    nodev.kind = ItemKind::cosmetic;
    nodev.price_pokoins = 50;
    check(buy_cosmetic(nodev, ledger, "buyer", "o6", 6, false).error ==
              PurchaseError::missing_developer,
          "a purchase needs a developer to credit");

    ShopItem crown;
    crown.id = "crown";
    crown.kind = ItemKind::cosmetic;
    crown.price_pokoins = 1'000;
    crown.developer_id = "dev";
    check(buy_cosmetic(crown, ledger, "buyer", "o7", 7, false).error ==
              PurchaseError::insufficient_pokoins,
          "a short wallet is refused");
    check(wallet_balance(ledger, "buyer") == 300,
          "a short wallet keeps its balance");
    check(name(PurchaseError::grants_power) == "grants_power",
          "purchase errors have names");
  }

  // GAME-07: a report is raised from a chat message and inherits that
  // message's session; chat is validated and rate limited per sender.
  {
    using namespace poko::moderation;
    ChatLog chat;
    const ChatAppendResult greeting = chat.append("s1", "p1", "gg", 100);
    check(greeting.ok() && greeting.message.session_id == "s1",
          "a chat message lands in its session");
    check(chat.append("s1", "p1", "", 100).error == ChatError::empty_body,
          "an empty message is refused");
    check(chat.append("s1", "p1", std::string(kMaxChatLength + 1, 'x'), 100)
                  .error == ChatError::too_long,
          "an oversized message is refused");
    check(chat.append("s1", "p1", "a\nb", 100).error == ChatError::control_char,
          "control characters are refused");
    check(chat.append("s1", "utf8", std::string("\xff", 1), 100).error == ChatError::control_char,
          "a lone invalid UTF-8 byte is refused");
    check(chat.append("s1", "utf8", std::string("\xc0\xaf", 2), 100).error == ChatError::control_char,
          "an overlong UTF-8 sequence is refused");
    check(chat.append("s1", "utf8", std::string("\xed\xa0\x80", 3), 100).error == ChatError::control_char,
          "a UTF-8 encoded surrogate is refused");
    check(chat.append("s1", "utf8", std::string("caf\xc3\xa9", 5), 100).ok(),
          "well-formed multi-byte UTF-8 is accepted");

    for (int i = 0; i < 4; ++i) {
      check(chat.append("s1", "p1", "spam", 100).ok(),
            "the burst allowance admits five messages");
    }
    check(chat.append("s1", "p1", "spam", 100).error == ChatError::rate_limited,
          "the sixth message in the window is refused");
    check(chat.append("s1", "p1", "later", 111).ok(),
          "the window frees the sender");
    check(name(ChatError::rate_limited) == "rate_limited",
          "chat errors have names");

    const ReportResult report =
        chat.report(greeting.message.id, "p2", "abuse", 200);
    check(report.ok(), "a report on a known message is accepted");
    check(report.report.session_id == "s1" &&
              report.report.message_id == greeting.message.id,
          "the report attaches to the message's session");
    check(chat.report(greeting.message.id, "p2", "again", 201).error ==
              ChatError::already_reported,
          "one reporter cannot report a message twice");
    check(chat.report("m404", "p2", "abuse", 201).error ==
              ChatError::unknown_message,
          "a report needs a real message");
    check(chat.report(greeting.message.id, "", "abuse", 201).error ==
              ChatError::empty_reporter,
          "a report needs a reporter");
    check(chat.report(greeting.message.id, "p3", "", 201).error ==
              ChatError::empty_reason,
          "a report needs a reason");
    check(chat.reports().size() == 1, "refused reports do not enter the log");
  }

  // GAME-06: leaderboard scores are server-owned. An unvalidated submission is
  // refused, and a player's recorded score never decreases.
  {
    using namespace poko::economy;
    std::vector<ScoreRow> board;
    const SubmitResult first = submit_score(board, "p1", 100, true);
    check(first.error == ScoreError::kNone && first.rank == 1,
          "a validated score takes rank 1");
    const SubmitResult forged = submit_score(board, "p2", 999'999'999, false);
    check(forged.error == ScoreError::kUnvalidated,
          "an unvalidated score is refused");
    check(board.size() == 1, "a refused score does not enter the board");
    check(submit_score(board, "p2", -1, true).error == ScoreError::kNegative,
          "a negative score is refused");
    check(submit_score(board, "p2", kMaxScore + 1, true).error ==
              ScoreError::kTooLarge,
          "an oversized score is refused");
    const SubmitResult second = submit_score(board, "p2", 150, true);
    check(second.rank == 1, "the higher score takes rank 1");
    check(rank_of(board, "p1") == 2, "the older score drops to rank 2");
    const SubmitResult improved = submit_score(board, "p1", 300, true);
    check(improved.rank == 1, "an improved score retakes rank 1");
    const SubmitResult worse = submit_score(board, "p1", 50, true);
    check(worse.rank == 1 && rank_of(board, "p1") == 1,
          "a worse score never downgrades the record");
    const std::vector<ScoreRow> top = top_scores(board, 1);
    check(top.size() == 1 && top[0].player == "p1" && top[0].score == 300,
          "the top view is best-first");
    check(rank_of(board, "absent") == 0, "an absent player has no rank");
  }

  // GAME-05 / C2: the server owns the save. Offline oven ticks stop after two
  // hours, and a lineage-valid push is accepted only when its state is
  // reachable from the server's - an impossible bun count keeps the server
  // copy and reports kRejectedImpossible.
  {
    using namespace poko::economy;
    check(offline_ticks(0) == 0, "no time away earns no ticks");
    check(offline_ticks(60) == 60, "one minute is sixty ticks");
    check(offline_ticks(kOfflineCapSeconds) == kOfflineCapSeconds,
          "the cap itself is still paid");
    check(offline_ticks(kOfflineCapSeconds + 3'600) == kOfflineCapSeconds,
          "an hour past the cap earns nothing more");
    check(offline_ticks(-5) == 0, "a backwards clock earns nothing");
    check(offline_buns(600, 3) == 1'800, "ten minutes at level 3 pays 1800");
    check(offline_buns(8 * 3'600, 3) == 3 * kOfflineCapSeconds,
          "eight hours away pays only the capped two");

    SaveEnvelope server;
    server.revision = 5;
    server.produced_at = 1'000;
    server.state.buns = 100;
    server.state.level = 3;
    server.state.clicks = 10;
    server.payload = "server";

    SaveEnvelope client;
    client.base_revision = 5;
    client.revision = 6;
    client.produced_at = 1'600;  // ten minutes later
    client.state.level = 3;
    client.state.clicks = 10;  // no clicks, pure offline bake
    client.state.buns = 100 + 1'800;  // level 3 for 600s
    client.payload = "client";
    const SaveSyncResult accepted = resolve_save(server, client, 2'000);
    check(accepted.resolution == SaveResolution::kAccepted,
          "a reachable successor is accepted");
    check(accepted.save.payload == "client" && accepted.save.revision == 6,
          "the accepted push becomes the save");

    // Lineage failures keep the server copy as kServerWins.
    SaveEnvelope stale = client;
    stale.base_revision = 4;
    check(resolve_save(server, stale, 2'000).resolution ==
              SaveResolution::kServerWins,
          "a stale base loses");
    SaveEnvelope ahead = client;
    ahead.base_revision = 6;
    check(resolve_save(server, ahead, 2'000).resolution ==
              SaveResolution::kServerWins,
          "a base ahead of the server loses");
    SaveEnvelope skipped = client;
    skipped.revision = 7;
    check(resolve_save(server, skipped, 2'000).resolution ==
              SaveResolution::kServerWins,
          "a skipped revision loses");

    // Lineage-valid but unreachable payloads are rejected as impossible.
    SaveEnvelope greedy = client;
    greedy.state.buns = 100 + 1'801;  // one bun past the capped bake
    const SaveSyncResult over = resolve_save(server, greedy, 2'000);
    check(over.resolution == SaveResolution::kRejectedImpossible,
          "a bun count the window cannot bake is rejected");
    check(over.save.payload == "server",
          "an impossible save keeps the server copy");

    SaveEnvelope future = client;
    future.produced_at = 3'000;  // ahead of now
    check(resolve_save(server, future, 2'000).resolution ==
              SaveResolution::kRejectedImpossible,
          "a save from the future is rejected");

    SaveEnvelope rewind = client;
    rewind.state.level = 2;  // oven level fell
    check(resolve_save(server, rewind, 2'000).resolution ==
              SaveResolution::kRejectedImpossible,
          "a dropped oven level is rejected");

    SaveEnvelope unclick = client;
    unclick.state.clicks = 9;  // clicks fell
    check(resolve_save(server, unclick, 2'000).resolution ==
              SaveResolution::kRejectedImpossible,
          "a dropped click count is rejected");

    // Clicks inside the window raise the reachable bun ceiling by rate() each.
    SaveEnvelope clicked = client;
    clicked.state.clicks = 15;  // five clicks in the window
    clicked.state.buns = 100 + 1'800 + 5 * (3 + 1);  // bake + rate() per click
    check(resolve_save(server, clicked, 2'000).resolution ==
              SaveResolution::kAccepted,
          "clicks in the window raise the reachable bun ceiling");
  }

  // GAME-04: a prestige reset spends buns and level and banks a permanent
  // multiplier. Achievements and lifetime buns survive the reset, and Pokoins
  // are not part of the state, so a reset has no path to hard currency.
  {
    using namespace poko::economy;
    check(prestige_multiplier(0) == kMultiplierScale, "zero prestige is 1.0x");
    check(prestige_multiplier(4) == kMultiplierScale + 4 * kPrestigeBonus,
          "each prestige adds a quarter");
    check(prestige_multiplier(-3) == kMultiplierScale,
          "negative prestige clamps to 1.0x");

    PrestigeState fresh;
    check(!can_prestige(fresh), "an empty bakery cannot prestige");
    fresh.buns = kMinPrestigeBuns - 1;
    check(!can_prestige(fresh), "one bun short cannot prestige");
    fresh.buns = kMinPrestigeBuns;
    check(can_prestige(fresh), "the threshold unlocks prestige");

    PrestigeState banked;
    banked.buns = 25'000;
    banked.level = 7;
    banked.lifetime_buns = 12'000;
    banked.achievements = 2;
    const PrestigeResult reset = prestige_reset(banked);
    check(reset.prestiged, "a funded bakery prestiges");
    check(reset.state.prestige == 1, "prestige goes up one");
    check(reset.state.buns == 0 && reset.state.level == 0,
          "buns and level reset to zero");
    check(reset.multiplier == kMultiplierScale + kPrestigeBonus,
          "the reset banks a 1.25x multiplier");
    check(reset.state.lifetime_buns == 12'000, "lifetime buns survive");
    check(reset.state.achievements == 2, "achievements survive the reset");

    PrestigeState poor;
    poor.buns = 5'000;
    poor.level = 3;
    const PrestigeResult reset_denied = prestige_reset(poor);
    check(!reset_denied.prestiged, "below the threshold nothing resets");
    check(reset_denied.state.buns == 5'000 && reset_denied.state.level == 3 &&
              reset_denied.state.prestige == 0,
          "a denied reset leaves the bakery intact");
    check(reset_denied.multiplier == kMultiplierScale, "a denied reset banks nothing");

    check(achievements_for(999) == 0, "no tier below 1k lifetime buns");
    check(achievements_for(1'000) == 1, "1k unlocks the first tier");
    check(achievements_for(100'000) == 3, "100k unlocks every tier");
    check(achievements_for(1'000'000) == 3, "tiers cap out");

    check(scale_buns(1'000, 1'250) == 1'250, "1.25x on 1000 buns is 1250");
    check(scale_buns(3, 1'500) == 5, "half-up rounding on 4.5");
    check(scale_buns(0, 1'250) == 0, "no base pays nothing");
    check(scale_buns(std::numeric_limits<std::int64_t>::max(),
                     std::numeric_limits<std::int64_t>::max()) ==
              std::numeric_limits<std::int64_t>::max(),
          "extreme scaling saturates instead of wrapping");
  }

  // GAME-03: buns stay local. The ledger refuses the soft currency, every
  // constructor mints a hard currency, and the Bakery rule has no channel to
  // name Pokoins or to ask for a host capability.
  {
    using namespace poko::economy;
    check(is_hard_currency("pokoins"), "pokoins is hard");
    check(is_hard_currency("shares"), "shares are hard");
    check(!is_hard_currency(kSoftCurrency), "buns are soft");
    check(!is_hard_currency("Buns"), "currency names are exact");

    Ledger soft;
    Transaction buns_tx;
    buns_tx.tx_id = "soft:1";
    buns_tx.currency = std::string(kSoftCurrency);
    buns_tx.rows = {{account_name(player_account("p1")), AccountType::player, 10},
                    {account_name(void_account()), AccountType::void_account, -10}};
    check(soft.post(buns_tx) == LedgerError::wrong_currency,
          "a balanced buns transfer is still refused");
    check(soft.total() == 0, "the refusal posts nothing");

    check(make_weekly_grant("p1", 1000, "2026-W49", 1).currency == "pokoins",
          "the weekly grant mints pokoins");
    check(make_play_payout("d1", 100, "s1", "b1", 1).currency == "pokoins",
          "a play payout mints pokoins");
    check(make_asset_buy("p1", "d1", 100, "o1", 1).currency == "pokoins",
          "an asset buy moves pokoins");
    check(make_server_rent("p1", 50, "r1", "2026-12", 1).currency == "pokoins",
          "server rent burns pokoins");

    std::ifstream rule(std::string(POKO_SOURCE_DIR) + "/assets/rules/bakery_click.mute");
    const std::string text((std::istreambuf_iterator<char>(rule)),
                           std::istreambuf_iterator<char>());
    check(!text.empty(), "the Bakery rule ships");
    check(text.find("pokoins") == std::string::npos, "the Bakery rule never names pokoins");
    check(text.find("allow:") == std::string::npos,
          "the Bakery rule asks for no host capability");
  }

  // EXC-04: the 24-hour breaker and the 5% position cap.
  {
    using namespace poko::economy;
    MarketGuard guard;
    check(guard.reference("g-5", 1000) == 0,
          "a quiet market has no reference");
    check(guard.check_trade("g-5", 100, 1000) == TradeError::none,
          "the first trade always passes");
    guard.observe("g-5", 100, 1000);

    check(guard.check_trade("g-5", 110, 4600) == TradeError::none,
          "exactly +10% is allowed");
    check(guard.check_trade("g-5", 111, 4600) ==
              TradeError::breaker_tripped,
          "above +10% trips the breaker");
    check(guard.check_trade("g-5", 90, 4600) == TradeError::none,
          "exactly -10% is allowed");
    check(guard.check_trade("g-5", 89, 4600) ==
              TradeError::breaker_tripped,
          "below -10% trips the breaker");
    check(guard.check_trade("g-5", 0, 4600) == TradeError::bad_price,
          "a zero price is refused");

    check(guard.check_trade("g-5", 200, 1000 + kBreakerWindow + 1) ==
              TradeError::none,
          "past the window the breaker releases");

    guard.observe("g-5", 105, 1000 + kBreakerWindow + 1);
    check(guard.reference("g-5", 1000 + kBreakerWindow + 1) == 105,
          "the window keeps only recent trades");

    check(MarketGuard::position_cap(10000) == 500,
          "5% of 10,000 is 500 shares");
    check(!MarketGuard::exceeds_position(495, 5, 10000),
          "exactly at the cap is allowed");
    check(MarketGuard::exceeds_position(496, 5, 10000),
          "above the cap is refused");
    check(!MarketGuard::exceeds_position(0, 0, 10000),
          "a zero buy never breaches the cap");
    check(MarketGuard::position_cap(0) == 0,
          "an unissued game has no position room");
    check(name(TradeError::breaker_tripped) == "breaker_tripped",
          "trade errors have names");
  }

  // EXC-05: dividends split the 15% pool by floor math.
  {
    using namespace poko::economy;
    const std::map<std::string, std::int64_t> holdings{
        {"player:a", 333}, {"player:b", 667}};
    const DividendPlan plan = plan_dividend(100, holdings, 1000);
    check(plan.distributed == 99 && plan.retained == 1,
          "floor math leaves the remainder in the pool");
    check(plan.shares.size() == 2, "every holder gets a share");
    check(plan.shares[0].account == "player:a" && plan.shares[0].amount == 33,
          "the first holder gets floor(33.3)");
    check(plan.shares[1].account == "player:b" && plan.shares[1].amount == 66,
          "the second holder gets floor(66.7)");

    const DividendPlan tiny = plan_dividend(2, {{"player:a", 1}}, 1000);
    check(tiny.shares.empty() && tiny.retained == 2,
          "a dust holding gets nothing and keeps the pool");

    check(plan_dividend(0, holdings, 1000).shares.empty(),
          "an empty pool pays nothing");
    check(plan_dividend(100, holdings, 0).shares.empty(),
          "an unissued game pays nothing");

    Ledger ledger;
    Transaction funding;
    funding.tx_id = "seed-pool";
    funding.type = TxType::dividend;
    funding.rows = {{dividend_pool_account("g-6"), AccountType::system, 100},
                    {"system:mint", AccountType::system, -100}};
    check(ledger.post(funding) == LedgerError::none, "the pool is funded");
    check(post_dividend(ledger, "g-6", 1'000'000, plan),
          "the dividend posts");
    check(ledger.balance("player:a") == 33 &&
              ledger.balance("player:b") == 66,
          "holders receive their exact shares");
    check(ledger.balance(dividend_pool_account("g-6")) == 1,
          "only the remainder stays in the pool");
    check(ledger.total() == 0, "the dividend is conserved");
    check(!post_dividend(ledger, "g-6", 1'000'000, plan),
          "the same week cannot pay twice");
    check(!post_dividend(ledger, "g-6", 2'000'000, DividendPlan{}),
          "an empty plan posts nothing");
    check(dividend_pool_account("g-6") == "system:dividend:g-6",
          "the pool account names the game");
  }

  { // ECO-03: faucet challenges, activity proof and per-bucket payout.
    using namespace poko::economy;
    auto kind = [](InputKind k) { return 1u << static_cast<unsigned>(k); };
    ActivityResponse good;
    good.kinds = kind(InputKind::movement) | kind(InputKind::chat) | kind(InputKind::menu);
    good.timing_variance_ms = 40;
    good.displacement = 2.5;

    Faucet standard("sess-f", "dev-f", FaucetMode::standard);
    const Challenge* first = standard.issue(0);
    check(first != nullptr && first->nonce.size() == 16, "16-byte challenge issued");
    const Challenge* again = standard.issue(10'000);
    check(again != nullptr && again->id == first->id, "one challenge per 30 s window");
    const Challenge* second = standard.issue(kFaucetChallengeIntervalMs);
    check(second != nullptr && second->id != first->id, "next window issues a new challenge");

    auto verdict = standard.respond(first->id, 0, good);
    check(verdict.counted && verdict.score == 940, "varied input passes with a score");
    check(standard.respond(first->id, 0, good).error == ResponseError::replayed,
          "a challenge answers once");
    check(standard.respond(second->id, kFaucetChallengeIntervalMs + kFaucetResponseWindowMs + 1,
                           good).error == ResponseError::expired,
          "answering after 20 s is expired");
    check(standard.respond(9999, 0, good).error == ResponseError::unknown_challenge,
          "unknown challenge refused");

    // Stationary earns zero, and clicks alone are never proof.
    ActivityResponse stationary = good;
    stationary.displacement = 0.0;
    Faucet idle("sess-i", "dev-i", FaucetMode::standard);
    const Challenge* idle_c = idle.issue(0);
    check(!idle.respond(idle_c->id, 0, stationary).counted, "stationary earns zero");

    ActivityResponse clicks;
    clicks.kinds = kind(InputKind::ui_click);
    clicks.click_count = 10'000;
    clicks.click_seq = 7;
    Faucet clicker("sess-c", "dev-c", FaucetMode::varied);
    const Challenge* click_c = clicker.issue(0);
    check(!clicker.respond(click_c->id, 0, clicks).counted,
          "raw click count is not activity proof");

    // A varied game passes only on varied interaction; the click kind needs a
    // fresh server sequence counter.
    ActivityResponse varied = good;
    varied.kinds = kind(InputKind::chat) | kind(InputKind::menu) | kind(InputKind::ui_click);
    varied.click_seq = 3;
    const Challenge* varied_c = clicker.issue(kFaucetChallengeIntervalMs);
    check(clicker.respond(varied_c->id, kFaucetChallengeIntervalMs, varied).counted,
          "chat, menu and a validated click pass the varied game");
    varied.click_seq = 0;
    const Challenge* no_seq = clicker.issue(2 * kFaucetChallengeIntervalMs);
    check(!clicker.respond(no_seq->id, 2 * kFaucetChallengeIntervalMs, varied).counted,
          "a click without the server sequence counter does not count");

    // Payout: at least 3 of the bucket's 4 challenges must pass.
    Faucet faucet("sess-p", "dev-p", FaucetMode::standard);
    int passed = 0;
    for (int i = 0; i < 4; ++i) {
      const std::uint64_t at = static_cast<std::uint64_t>(i) * kFaucetChallengeIntervalMs;
      const Challenge* c = faucet.issue(at);
      ActivityResponse r = good;
      if (i == 3) r.displacement = 0.0; // one miss
      if (faucet.respond(c->id, at, r).counted) ++passed;
    }
    check(passed == 3, "three of four challenges pass");
    const PayoutBucketRecord* bucket = faucet.record(0);
    check(bucket != nullptr && bucket->challenges == 4 && bucket->passes == 3,
          "payout_bucket records challenges and passes");
    check(bucket != nullptr && bucket->best_score == 940,
          "payout_bucket records the score");
    auto payout = faucet.claim(0, 100'000);
    check(payout.has_value() && payout->type == TxType::play_payout &&
              payout->rows.size() == 2 && payout->rows[1].delta == kFaucetBucketPayout,
          "a passing bucket pays the developer 5");
    check(payout.has_value() &&
              payout->idem_key == "play_payout:sess-p:b0",
          "payout is idempotent per session bucket");
    check(!faucet.claim(0, 100'000).has_value(), "a bucket pays once");

    Faucet failing("sess-x", "dev-x", FaucetMode::standard);
    for (int i = 0; i < 4; ++i) {
      const std::uint64_t at = static_cast<std::uint64_t>(i) * kFaucetChallengeIntervalMs;
      const Challenge* c = failing.issue(at);
      ActivityResponse r = good;
      if (i < 2) r.displacement = 0.0; // only two pass
      failing.respond(c->id, at, r);
    }
    check(!failing.claim(0, 100'000).has_value(),
          "two of four passing challenges pay nothing");

    // Payouts resume on the next day; a day's 720 buckets pay 3,600, under the
    // 5,000 daily cap, so the cap only guards mixed faucets.
    Faucet daily("sess-day", "dev-day", FaucetMode::standard);
    int paid_buckets = 0;
    for (int b = 0; b < 1440; ++b) {
      const std::uint64_t base = static_cast<std::uint64_t>(b) * kFaucetBucketMs;
      for (int i = 0; i < 4; ++i) {
        const std::uint64_t at = base + static_cast<std::uint64_t>(i) * kFaucetChallengeIntervalMs;
        const Challenge* c = daily.issue(at);
        daily.respond(c->id, at, good);
      }
      if (daily.claim(static_cast<std::uint64_t>(b), base + 100'000).has_value()) {
        ++paid_buckets;
      }
    }
    check(paid_buckets == 1440, "payouts continue across days");
  }

  { // ECO-06 + EXC-06: economy fraud signals open cases; wash trades reverse.
    using namespace poko::economy;
    using namespace poko::moderation;
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    FraudMonitor monitor(cases);

    FraudObservation wash;
    wash.signal = FraudSignal::wash_trade;
    wash.game_id = "g-9";
    wash.session_id = "s-9";
    wash.suspect_ids = {"player:a", "player:b"};
    wash.occurrences = 2;
    wash.amount = 500;
    const FraudCase first = monitor.report(wash, 100);
    check(first.opened && cases.size() == 1, "a wash-trade signal opens a case");
    check(cases.find(first.case_id) != nullptr &&
              cases.find(first.case_id)->status == CaseStatus::open,
          "the fraud case starts Open with no auto-ban");
    const FraudCase repeat = monitor.report(wash, 200);
    check(!repeat.opened && repeat.case_id == first.case_id && cases.size() == 1,
          "a repeated signal reuses the case");

    wash.occurrences = 1;
    wash.suspect_ids = {"player:c"};
    check(!monitor.report(wash, 300).opened, "one wash observation is below threshold");

    FraudObservation young;
    young.signal = FraudSignal::young_max_payout;
    young.game_id = "g-9";
    young.suspect_ids = {"player:y"};
    young.young_accounts = true;
    young.amount = 4'999;
    check(!monitor.report(young, 400).opened, "young account below the cap is quiet");
    young.amount = 5'000;
    check(monitor.report(young, 500).opened, "young account at the cap opens a case");

    FraudObservation velocity;
    velocity.signal = FraudSignal::balance_velocity;
    velocity.game_id = "g-9";
    velocity.suspect_ids = {"player:v"};
    velocity.sigma = 4.9;
    check(!monitor.report(velocity, 600).opened, "4.9 sigma is below the velocity line");
    velocity.sigma = 5.0;
    check(monitor.report(velocity, 700).opened, "5 sigma opens a case");

    FraudObservation shared;
    shared.signal = FraudSignal::shared_device;
    shared.game_id = "g-9";
    shared.suspect_ids = {"player:s1", "player:s2"};
    shared.occurrences = 1;
    check(monitor.report(shared, 800).opened, "a shared device opens a case");

    FraudObservation same_input;
    same_input.signal = FraudSignal::identical_input_hash;
    same_input.game_id = "g-9";
    same_input.suspect_ids = {"player:i1", "player:i2"};
    check(!monitor.report(same_input, 900).opened, "one identical hash is quiet");
    same_input.occurrences = 2;
    check(monitor.report(same_input, 1'000).opened, "two accounts on one input hash open a case");

    // EXC-06: alternating self-priced trades are a wash and reverse cleanly.
    const std::size_t cases_before = cases.size();
    WashTradeGuard guard(monitor);
    auto trade = [](std::string tx, std::string buyer, std::string seller,
                    std::int64_t price, std::uint64_t at) {
      Trade t;
      t.tx_id = std::move(tx);
      t.game_id = "g-9";
      t.session_id = "s-9";
      t.buyer = std::move(buyer);
      t.seller = std::move(seller);
      t.share_id = "cid-1";
      t.price_milli = price;
      t.quantity = 30;
      t.at = at;
      t.pokoin_rows = {
          {"player:" + t.buyer, AccountType::player, -30},
          {"player:" + t.seller, AccountType::player, 25},
          {"void", AccountType::void_account, 5},
      };
      return t;
    };
    check(!guard.observe(trade("t1", "a", "b", 1'000, 0), 0).flagged, "one trade is not a wash");
    check(!guard.observe(trade("t2", "b", "a", 1'005, 1'000), 0).flagged,
          "two trades are not a wash");
    check(!guard.observe(trade("t3", "a", "b", 995, 2'000), 0).flagged,
          "three trades are not a wash");
    const WashFinding wash_case = guard.observe(trade("t4", "b", "a", 1'000, 3'000), 3'000);
    check(wash_case.flagged && !wash_case.self_trade && wash_case.case_id.size() != 0,
          "four alternating near-equal trades open a wash case");
    check(wash_case.evidence_tx_ids.size() == 4, "every wash trade is evidence");
    check(cases.size() == cases_before + 1, "the wash opens exactly one case");
    const Transaction reversal = wash_case.reversal(wash_case.case_id, 4'000);
    check(reversal.type == TxType::reversal && reversal.rows.size() == 12,
          "reversal undoes every row of every flagged trade");
    std::int64_t reversal_sum = 0;
    std::int64_t account_a = 0;
    for (const LedgerRow& row : reversal.rows) {
      reversal_sum += row.delta;
      if (row.account == "player:a") account_a += row.delta;
    }
    check(reversal_sum == 0, "the wash reversal balances");
    check(account_a == 10, "the wash nets back to the pre-trade balance");

    // Self-trading flags on the first trade.
    check(!guard.observe(trade("t5", "a", "b", 1'000, 5'000), 5'000).flagged,
          "a normal fifth trade is not a new wash");
    const WashFinding self = guard.observe(trade("t6", "c", "c", 1'000, 6'000), 6'000);
    check(self.flagged && self.self_trade && self.case_id.size() != 0,
          "a self-trade opens its own case");

    // Wide price swings are not a wash.
    ImmutableAuditLog audit2;
    CaseBook cases2(audit2);
    FraudMonitor monitor2(cases2);
    WashTradeGuard guard2(monitor2);
    guard2.observe(trade("u1", "a", "b", 1'000, 0), 0);
    guard2.observe(trade("u2", "b", "a", 1'100, 1'000), 0);
    guard2.observe(trade("u3", "a", "b", 900, 2'000), 0);
    check(!guard2.observe(trade("u4", "b", "a", 1'050, 3'000), 3'000).flagged,
          "a 20% price swing is not a wash");
  }

  {  // COM-01 acceptance: contributor portal — role declared, versioned
     // agreement, Trusted after five accepted changes, maintainer only by
     // nomination at twenty, offboarding keeps badges, rewards never Pokoins.
    static_assert(!kContributorAwardsPokoins);
    auto throws = [&](auto fn, const char* what) {
      bool threw = false;
      try { fn(); } catch (const std::exception&) { threw = true; }
      check(threw, what);
    };
    auto submission = [](const std::string& author) {
      ChangeSubmission s;
      s.author = author;
      s.dco_signed = true;
      s.reviewers = {"reviewer-a", "reviewer-b"};
      return s;
    };

    ContributorPortal portal;
    portal.register_verified("dev-1");
    check(portal.find("dev-1").has_value() && !portal.find("dev-1")->role_declared(),
          "a verified account starts with no role");
    portal.declare_role("dev-1", ContributionRole::code_contributor);
    check(portal.find("dev-1")->role_declared() &&
              portal.find("dev-1")->role == ContributionRole::code_contributor,
          "the declared role is recorded");
    portal.declare_role("dev-1", ContributionRole::code_contributor);

    // Agreement comes after the role and must be the current version.
    portal.register_verified("dev-3");
    throws([&] { portal.accept_agreement("dev-3", kContributorAgreementVersion); },
           "agreement before role is refused");
    throws([&] { portal.accept_agreement("dev-1", kContributorAgreementVersion - 1); },
           "a stale agreement version is refused");
    throws([&] { portal.submit_change("dev-1", submission("dev-1")); },
           "a change without the agreement is refused");
    check(portal.find("dev-1")->accepted_changes == 0, "a refusal changes nothing");
    portal.accept_agreement("dev-1", kContributorAgreementVersion);
    check(portal.find("dev-1")->agreement_current(), "the current agreement is accepted");

    // Reviews: DCO, two distinct reviewers, no self-review, no duplicates.
    ChangeSubmission no_dco = submission("dev-1");
    no_dco.dco_signed = false;
    throws([&] { portal.submit_change("dev-1", no_dco); }, "a change without DCO is refused");
    ChangeSubmission one_reviewer = submission("dev-1");
    one_reviewer.reviewers = {"reviewer-a"};
    throws([&] { portal.submit_change("dev-1", one_reviewer); },
           "one reviewer is not enough");
    ChangeSubmission self_review = submission("dev-1");
    self_review.reviewers = {"reviewer-a", "dev-1"};
    throws([&] { portal.submit_change("dev-1", self_review); }, "self-review is refused");
    ChangeSubmission duplicate = submission("dev-1");
    duplicate.reviewers = {"reviewer-a", "reviewer-a"};
    throws([&] { portal.submit_change("dev-1", duplicate); },
           "two slots from one reviewer are refused");
    ChangeSubmission wrong_author = submission("someone-else");
    throws([&] { portal.submit_change("dev-1", wrong_author); },
           "a submission naming another author is refused");
    ChangeSubmission blank_author = submission("");
    throws([&] { portal.submit_change("dev-1", blank_author); },
           "a submission without an author is refused");
    ChangeSubmission empty_reviewer = submission("dev-1");
    empty_reviewer.reviewers = {"reviewer-a", ""};
    throws([&] { portal.submit_change("dev-1", empty_reviewer); },
           "an empty reviewer id is refused");
    check(portal.find("dev-1")->accepted_changes == 0,
          "author and reviewer refusals change nothing");
    check(portal.submit_change("dev-1", submission("dev-1")) == 1,
          "a signed, twice-reviewed change is accepted");
    auto profile = portal.find("dev-1");
    check(profile->badges.size() == 1 && profile->badges[0] == "code_contributor",
          "the first accepted change awards the role badge");
    check(profile->trust == ContributorTrust::verified, "the first change stays Verified");

    for (int i = 0; i < 4; ++i) portal.submit_change("dev-1", submission("dev-1"));
    check(portal.find("dev-1")->accepted_changes == 5, "five changes accepted");
    check(portal.find("dev-1")->trust == ContributorTrust::trusted,
          "five accepted changes promote to Trusted");
    throws([&] { portal.nominate_maintainer("dev-1"); },
           "maintainer nomination before twenty changes is refused");
    for (int i = 0; i < 15; ++i) portal.submit_change("dev-1", submission("dev-1"));
    check(portal.find("dev-1")->trust == ContributorTrust::trusted,
          "accepted work alone never confers maintainer");
    portal.nominate_maintainer("dev-1");
    check(portal.find("dev-1")->trust == ContributorTrust::maintainer &&
              portal.find("dev-1")->maintainer_nominated,
          "nomination at twenty changes makes a maintainer");

    // The role locks once reviewed work exists; policies follow the role.
    portal.register_verified("dev-2");
    portal.declare_role("dev-2", ContributionRole::translator);
    portal.accept_agreement("dev-2", kContributorAgreementVersion);
    portal.submit_change("dev-2", submission("dev-2"));
    throws([&] { portal.declare_role("dev-2", ContributionRole::code_contributor); },
           "the role locks after the first accepted change");
    check(role_policy(ContributionRole::moderator_volunteer).hidden_identity,
          "moderator volunteers keep a hidden identity");
    check(role_policy(ContributionRole::server_host).needs_donor_agreement,
          "server hosts work under the donor agreement");
    check(role_policy(ContributionRole::translator).reputation_only,
          "contribution rewards are reputation only");

    // Offboarding keeps the badges and revokes access.
    portal.offboard("dev-1");
    auto offboarded = portal.find("dev-1");
    check(offboarded->access_revoked && offboarded->badges.size() == 1,
          "offboarding keeps badges and revokes access");
    throws([&] { portal.submit_change("dev-1", submission("dev-1")); },
           "an offboarded contributor cannot submit");
    throws([&] { portal.register_verified("dev-1"); }, "registering twice is refused");
    check(!portal.find("nobody").has_value(), "unknown accounts are not contributors");
  }

  {  // COM-02 acceptance: the CLA keeps copyright and licenses the work; a
     // commit without a DCO sign-off is rejected, one unsigned commit refuses
     // the whole submission, and the portal's dco_signed flag then has a
     // verified source instead of a caller-asserted one.
    ClaRegistry cla;
    check(!cla.current("dev-4"), "no accepted CLA means not current");
    auto acceptance = cla.accept("dev-4", kClaVersion);
    check(acceptance.grant.keeps_copyright, "the contributor keeps copyright");
    check(acceptance.grant.perpetual && acceptance.grant.worldwide &&
              acceptance.grant.royalty_free && acceptance.grant.no_charge &&
              acceptance.grant.irrevocable && acceptance.grant.sublicensable,
          "the CLA grants a perpetual, worldwide, royalty-free licence");
    check(cla.current("dev-4"), "the accepted version is current");
    auto stored = cla.find("dev-4");
    check(stored.has_value() && stored->version == kClaVersion,
          "the acceptance carries its version");
    bool stale = false;
    try { cla.accept("dev-5", kClaVersion - 1); } catch (const std::runtime_error&) { stale = true; }
    check(stale, "a stale CLA version is refused");

    auto commit = [](std::string sha, std::string message) {
      return Commit{std::move(sha), "Dev Four", "dev4@example.org", std::move(message)};
    };
    const std::string signed_off = "Signed-off-by: Dev Four <dev4@example.org>";

    check(verify_dco(commit("c1", "Fix the tick loop\n\n" + signed_off + "\n")).accepted,
          "a signed commit passes DCO");
    check(verify_dco(commit("c2", "Fix the tick loop\r\n\r\n" + signed_off + "\r\n")).accepted,
          "a CRLF commit message passes DCO");
    auto unsigned_commit = verify_dco(commit("c3", "Fix the tick loop\n"));
    check(!unsigned_commit.accepted, "an unsigned commit is rejected");
    check(unsigned_commit.reason == "dco sign-off missing",
          "the unsigned commit names the missing sign-off");
    check(!verify_dco(commit("c4", "Fix the tick loop\n\nWe now require " + signed_off + "\n"))
               .accepted,
          "a sign-off mentioned in the body does not count");
    auto other = verify_dco(
        commit("c5", "Fix the tick loop\n\nSigned-off-by: Grace Hopper <grace@example.org>\n"));
    check(!other.accepted && other.reason == "dco sign-off does not match the author",
          "a sign-off for another identity is refused");
    auto malformed = verify_dco(commit("c6", "Fix the tick loop\n\nSigned-off-by: Dev Four\n"));
    check(!malformed.accepted && malformed.reason == "dco sign-off malformed",
          "a sign-off without an email is malformed");
    auto trailing = verify_dco(commit(
        "c6b", "Fix the tick loop\n\nSigned-off-by: Dev Four <dev4@example.org> (cherry picked)\n"));
    check(!trailing.accepted && trailing.reason == "dco sign-off malformed",
          "trailing text after the sign-off's email is malformed");

    ContributionGate gate(cla);
    check(gate.verify("dev-4", {commit("c6c", "Fix the tick loop\n\n" + signed_off + "\n")}).accepted &&
              gate.accepted_commits() == 0,
          "verify() checks the DCO without recording");
    auto mixed = gate.submit("dev-4", {commit("c7", "Fix the tick loop\n\n" + signed_off + "\n"),
                                       commit("c8", "Fix the spawn race\n")});
    check(!mixed.accepted, "one unsigned commit refuses the whole submission");
    check(mixed.reason.find("c8") != std::string::npos, "the refusal names the unsigned commit");
    check(gate.accepted_commits() == 0, "a refusal records nothing");
    auto unlicensed = gate.submit("dev-5", {commit("c9", "Fix the tick loop\n\n" + signed_off + "\n")});
    check(!unlicensed.accepted &&
              unlicensed.reason == "cla is not accepted at the current version",
          "a submission without the CLA is refused");
    auto accepted = gate.submit("dev-4", {commit("c10", "Fix the tick loop\n\n" + signed_off + "\n"),
                                          commit("c11", "Fix the spawn race\n\n" + signed_off + "\n")});
    check(accepted.accepted && gate.accepted_commits() == 2,
          "the CLA and signed commits are accepted");

    ContributorPortal portal;
    portal.register_verified("dev-4");
    portal.declare_role("dev-4", ContributionRole::code_contributor);
    portal.accept_agreement("dev-4", kContributorAgreementVersion);
    ChangeSubmission submission;
    submission.author = "dev-4";
    submission.dco_signed = accepted.accepted;
    submission.reviewers = {"reviewer-a", "reviewer-b"};
    check(portal.submit_change("dev-4", submission) == 1,
          "a gate-approved change reaches the portal signed");
  }

  {  // COM-03 acceptance: the onboarding ladder — one ordered path from a
     // verified account to Trusted. Every rung refuses out of order, the DCO
     // flag comes from the gate, and five verified changes promote.
    ClaRegistry cla;
    ContributorPortal portal;
    OnboardingLadder ladder(portal, cla);
    const std::vector<std::string> reviewers{"reviewer-a", "reviewer-b"};
    const auto change = [](const std::string& sha, const std::string& note) {
      return Commit{sha, "Dev Six", "dev6@example.org",
                    "Change " + note + "\n\nSigned-off-by: Dev Six <dev6@example.org>\n"};
    };
    const auto refused = [](auto&& fn) {
      try { fn(); } catch (const std::exception&) { return true; }
      return false;
    };

    check(ladder.status("dev-6").rung == OnboardingRung::unregistered,
          "an unknown account is unregistered");
    check(ladder.status("dev-6").next_step == "verify the account",
          "the first rung names its step");
    check(refused([&] { ladder.declare_role("dev-6", ContributionRole::code_contributor); }),
          "a role before joining is refused");
    check(ladder.join("dev-6").rung == OnboardingRung::verified, "joining verifies the account");
    check(refused([&] { ladder.accept_agreement("dev-6", kContributorAgreementVersion); }),
          "the agreement before the role is refused");
    check(ladder.declare_role("dev-6", ContributionRole::code_contributor).rung ==
              OnboardingRung::role_declared,
          "declaring a role moves the rung");
    check(refused([&] { ladder.sign_cla("dev-6", kClaVersion); }),
          "the CLA before the agreement is refused");
    check(ladder.accept_agreement("dev-6", kContributorAgreementVersion).rung ==
              OnboardingRung::agreement_accepted,
          "accepting the agreement moves the rung");
    check(ladder.status("dev-6").next_step == "sign the CLA", "the next step is the CLA");
    check(refused([&] { ladder.submit_change("dev-6", {change("s0", "one")}, reviewers); }),
          "a change before the CLA is refused");
    check(ladder.sign_cla("dev-6", kClaVersion).rung == OnboardingRung::licensed,
          "signing the CLA reaches the licensed rung");

    check(refused([&] {
            ladder.submit_change("dev-6",
                                 {Commit{"s1", "Dev Six", "dev6@example.org", "Unsigned change\n"}},
                                 reviewers);
          }),
          "an unsigned change is refused by the gate");
    check(ladder.status("dev-6").accepted_changes == 0,
          "a refused change leaves the count at zero");
    check(refused([&] { ladder.submit_change("dev-6", {change("s2", "two")}, {"reviewer-a"}); }),
          "one reviewer is refused after the gate passes");
    check(ladder.status("dev-6").accepted_changes == 0,
          "a refused review leaves the count at zero");
    check(ladder.accepted_commits() == 0,
          "a review refusal leaves the gate tally untouched (COM-03)");

    for (int i = 1; i <= 4; ++i) {
      check(ladder.submit_change("dev-6", {change("u" + std::to_string(i), "step")}, reviewers) ==
                i,
            "each gate-verified change counts");
    }
    const auto four = ladder.status("dev-6");
    check(four.rung == OnboardingRung::contributing && four.accepted_changes == 4,
          "four changes leave the contributor contributing");
    check(ladder.submit_change("dev-6", {change("u5", "five")}, reviewers) == 5,
          "the fifth change is accepted through the ladder");
    const auto trusted = ladder.status("dev-6");
    check(trusted.rung == OnboardingRung::trusted, "five verified changes promote to Trusted");
    check(trusted.next_step == "submit a reviewed change",
          "a fresh trusted contributor is short of a nomination");
    check(refused([&] { ladder.nominate_maintainer("dev-6"); }),
          "a nomination before twenty changes is refused");

    ladder.offboard("dev-6");
    check(refused([&] { ladder.submit_change("dev-6", {change("u6", "six")}, reviewers); }),
          "an offboarded contributor cannot submit");
    check(ladder.accepted_commits() == 5,
          "a revoked-profile refusal leaves the gate tally at five (COM-03)");
    const auto offboarded = ladder.status("dev-6");
    check(offboarded.accepted_changes == 5 && offboarded.rung == OnboardingRung::trusted,
          "offboarding keeps the accepted count, the badges and the trust");
    check(offboarded.next_step == "access is revoked",
          "a revoked contributor is told so instead of the next rung");
  }

  {  // COM-06 acceptance: community council election — trusted contributors
     // stand and vote, the top five sit for a term, and the council can only
     // advise.
    ClaRegistry cla;
    ContributorPortal portal;
    OnboardingLadder ladder(portal, cla);
    CommunityCouncil council(ladder);
    const std::vector<std::string> reviewers{"reviewer-a", "reviewer-b"};
    const auto refused = [](auto&& fn) {
      try { fn(); } catch (const std::exception&) { return true; }
      return false;
    };
    const auto promote = [&](const std::string& id, const std::string& name,
                             const std::string& email) {
      ladder.join(id);
      ladder.declare_role(id, ContributionRole::code_contributor);
      ladder.accept_agreement(id, kContributorAgreementVersion);
      ladder.sign_cla(id, kClaVersion);
      for (int i = 1; i <= kTrustedAfterAcceptedChanges; ++i) {
        ladder.submit_change(
            id,
            {Commit{id + "-c" + std::to_string(i), name, email,
                    "Change\n\nSigned-off-by: " + name + " <" + email + ">\n"}},
            reviewers);
      }
    };
    promote("cand-1", "Dev Seven", "dev7@example.org");
    promote("cand-2", "Dev Eight", "dev8@example.org");
    check(ladder.status("cand-1").rung == OnboardingRung::trusted &&
              ladder.status("cand-2").rung == OnboardingRung::trusted,
          "both candidates reach Trusted before the election");
    ladder.join("outsider");

    council.open(1000);
    check(refused([&] { council.nominate("outsider", 1000); }),
          "only a trusted contributor can stand");
    council.nominate("cand-1", 1000);
    council.nominate("cand-2", 1000);
    check(refused([&] { council.nominate("cand-1", 1000); }),
          "a duplicate nomination is refused");
    check(refused([&] { council.vote("cand-1", "cand-1", 1000); }), "a self-vote is refused");
    check(refused([&] { council.vote("outsider", "cand-1", 1000); }),
          "only a trusted contributor can vote");
    council.vote("cand-1", "cand-2", 1000);
    check(refused([&] { council.vote("cand-1", "cand-2", 1000); }),
          "a contributor gets one ballot");
    check(refused([&] { council.vote("cand-2", "outsider", 1000); }),
          "a vote for an un-nominated candidate is refused");
    council.vote("cand-2", "cand-1", 1000);
    check(refused([&] { council.close(1000 + kElectionTicks - 1); }),
          "the ballot cannot close before its window ends");
    const std::uint64_t closed_at = 1000 + kElectionTicks;
    const auto elected = council.close(closed_at);
    check(elected == std::vector<std::string>{"cand-1", "cand-2"},
          "the tally seats both candidates, ties broken by account id");
    check(council.is_member("cand-1", closed_at) && !council.is_member("outsider", closed_at),
          "only elected contributors sit on the council");
    check(refused([&] { council.advise("outsider", "budget", "spend less", closed_at); }),
          "a non-member cannot advise");
    const auto memo = council.advise("cand-1", "budget", "hold the line", closed_at);
    check(memo.author == "cand-1" && memo.topic == "budget" && memo.text == "hold the line",
          "a member's advice records its author");
    check(refused([&] { council.open(closed_at + 1); }),
          "a new election waits for the running term to end");
    check(council.members(closed_at + kTermTicks).empty(), "the term ends after 180 days");
    check(refused([&] { council.advise("cand-1", "budget", "after the term",
                                       closed_at + kTermTicks); }),
          "a former member can no longer advise");

    council.open(closed_at + kTermTicks);
    check(council.close(closed_at + kTermTicks + kElectionTicks).empty(),
          "a ballot with no nominees seats nobody");

    static_assert(!CanBan<CommunityCouncil> && !CanSuspend<CommunityCouncil> &&
                      !CanSetBalance<CommunityCouncil> && !CanPublishRelease<CommunityCouncil>,
                  "the council is advisory only");
  }

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "step-up tests passed\n";
  return 0;
}
