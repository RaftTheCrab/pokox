#include "poko/mod/replay_clips.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "MOD-11 failed: " << message << '\n';
    std::exit(1);
  }
}

poko::mod::SessionRecording recording(std::string id, std::uint64_t recorded_at) {
  poko::mod::SessionRecording r;
  r.session_id = std::move(id);
  r.game_id = "g-1";
  r.source_cid = "cid-" + r.session_id;
  r.participants = {"p-1", "p-2"};
  r.first_tick = 1000;
  r.last_tick = 5000;
  r.recorded_at = recorded_at;
  return r;
}
}  // namespace

int main() {
  using namespace poko::mod;
  static_assert(!kClipEditable, "clips must stay read-only references");
  static_assert(!kClipIncludesEconomyFields, "clips must not carry economy fields");
  static_assert(!kClipIncludesModeratorOverlay, "clips must not carry the mod overlay");

  ClipBook book;
  const std::uint64_t recorded = 10'000;
  const std::uint64_t now = 20'000;
  const std::uint64_t expiry = recorded + kReplayRetention;

  // Session registration is validated.
  auto bad = recording("", recorded);
  check(book.register_session(bad) == ClipError::empty_id, "empty session id accepted");
  bad = recording("s-x", recorded); bad.game_id.clear();
  check(book.register_session(bad) == ClipError::empty_game, "empty game accepted");
  bad = recording("s-x", recorded); bad.source_cid.clear();
  check(book.register_session(bad) == ClipError::empty_cid, "empty cid accepted");
  bad = recording("s-x", recorded); bad.participants.clear();
  check(book.register_session(bad) == ClipError::no_participants, "no participants accepted");
  bad = recording("s-x", recorded); bad.last_tick = bad.first_tick;
  check(book.register_session(bad) == ClipError::invalid_ticks, "empty tick range accepted");
  check(book.register_session(recording("s-1", recorded)) == ClipError::none,
        "valid session refused");
  check(book.register_session(recording("s-1", recorded)) == ClipError::duplicate_session,
        "duplicate session accepted");

  // Clip creation is bounded and participant-only.
  check(book.create("", "s-1", "p-1", 1000, 1100, ClipVisibility::friends, now) ==
            ClipError::empty_id,
        "empty clip id accepted");
  check(book.create("c-1", "nope", "p-1", 1000, 1100, ClipVisibility::friends, now) ==
            ClipError::unknown_session,
        "unknown session clipped");
  check(book.create("c-1", "s-1", "p-9", 1000, 1100, ClipVisibility::friends, now) ==
            ClipError::not_participant,
        "non-participant clipped a session");
  check(book.create("c-1", "s-1", "p-1", 1100, 1100, ClipVisibility::friends, now) ==
            ClipError::invalid_ticks,
        "empty range accepted");
  check(book.create("c-1", "s-1", "p-1", 900, 1100, ClipVisibility::friends, now) ==
            ClipError::out_of_range,
        "range before recording accepted");
  check(book.create("c-1", "s-1", "p-1", 4900, 5001, ClipVisibility::friends, now) ==
            ClipError::out_of_range,
        "range past recording accepted");
  check(book.create("c-1", "s-1", "p-1", 1000, 1000 + kClipMinTicks - 1,
                    ClipVisibility::friends, now) == ClipError::too_short,
        "too-short clip accepted");
  check(book.create("c-1", "s-1", "p-1", 1000, 1000 + kClipMaxTicks + 1,
                    ClipVisibility::friends, now) == ClipError::too_long,
        "too-long clip accepted");
  check(book.create("c-1", "s-1", "p-1", 1000, 1100, ClipVisibility::friends, expiry) ==
            ClipError::recording_expired,
        "expired recording clipped");
  check(book.size() == 0, "a refused clip was stored");

  check(book.create("c-1", "s-1", "p-1", 1000, 1000 + kClipMaxTicks,
                    ClipVisibility::friends, now) == ClipError::none,
        "max-length clip refused");
  check(book.create("c-1", "s-1", "p-1", 2000, 2100, ClipVisibility::friends, now) ==
            ClipError::duplicate_clip,
        "duplicate clip id accepted");
  const Clip* c1 = book.find("c-1");
  check(c1 && c1->source_cid == "cid-s-1" && c1->game_id == "g-1" &&
            c1->ticks() == kClipMaxTicks && c1->expires_at == expiry &&
            c1->state == ClipState::live,
        "clip record wrong");

  // Visibility.
  check(book.can_view("nope", "p-1", false, now) == ClipError::unknown_clip,
        "unknown clip viewable");
  check(book.can_view("c-1", "p-1", false, now) == ClipError::none, "owner refused");
  check(book.can_view("c-1", "p-7", false, now) == ClipError::not_permitted,
        "stranger saw a friends clip");
  check(book.can_view("c-1", "p-7", true, now) == ClipError::none, "friend refused");
  check(book.set_visibility("c-1", "p-2", ClipVisibility::everyone, now) ==
            ClipError::not_owner,
        "non-owner changed visibility");
  check(book.set_visibility("c-1", "p-1", ClipVisibility::everyone, now) == ClipError::none,
        "owner visibility change refused");
  check(book.can_view("c-1", "p-7", false, now) == ClipError::none,
        "public clip refused to stranger");
  check(book.set_visibility("c-1", "p-1", ClipVisibility::owner_only, now) ==
            ClipError::none,
        "owner_only change refused");
  check(book.can_view("c-1", "p-7", true, now) == ClipError::not_permitted,
        "friend saw an owner-only clip");

  // Views count only when allowed.
  check(book.record_view("c-1", "p-7", true, now) == ClipError::not_permitted,
        "refused view recorded");
  check(book.find("c-1")->view_count == 0, "refused view counted");
  check(book.record_view("c-1", "p-1", false, now) == ClipError::none, "owner view refused");
  check(book.find("c-1")->view_count == 1, "allowed view not counted");

  // Evidence lock suspends clips and blocks new ones.
  check(!book.lock_session_evidence("nope"), "unknown session locked");
  const auto suspended = book.lock_session_evidence("s-1");
  check(suspended && *suspended == 1, "lock did not suspend the live clip");
  check(book.find("c-1")->state == ClipState::suspended_evidence_lock,
        "clip not suspended under lock");
  check(book.can_view("c-1", "p-1", false, now) == ClipError::not_available,
        "suspended clip viewable");
  check(book.set_visibility("c-1", "p-1", ClipVisibility::everyone, now) ==
            ClipError::not_available,
        "suspended clip visibility changed");
  check(book.create("c-2", "s-1", "p-1", 2000, 2100, ClipVisibility::everyone, now) ==
            ClipError::evidence_locked,
        "locked session clipped");
  check(book.active_count("p-1", now) == 1, "suspended clip not counted active");
  const auto restored = book.unlock_session_evidence("s-1");
  check(restored && *restored == 1, "unlock did not restore the clip");
  check(book.can_view("c-1", "p-1", false, now) == ClipError::none,
        "restored clip not viewable");

  // Owner delete and moderation removal are final; a lock cycle does not revive them.
  check(book.create("c-2", "s-1", "p-1", 2000, 2100, ClipVisibility::everyone, now) ==
            ClipError::none,
        "second clip refused");
  check(book.delete_by_owner("c-2", "p-2") == ClipError::not_owner, "non-owner deleted");
  check(book.delete_by_owner("c-2", "p-1") == ClipError::none, "owner delete refused");
  check(book.delete_by_owner("c-2", "p-1") == ClipError::not_available, "deleted twice");
  check(book.can_view("c-2", "p-1", false, now) == ClipError::not_available,
        "deleted clip viewable");

  check(book.remove_by_moderation("nope", "case-9") == ClipError::unknown_clip,
        "unknown clip removed");
  check(book.remove_by_moderation("c-1", "") == ClipError::empty_case,
        "removal without a case accepted");
  check(book.find("c-1")->state == ClipState::live, "caseless removal changed state");
  check(book.remove_by_moderation("c-1", "case-9") == ClipError::none, "removal refused");
  check(book.find("c-1")->state == ClipState::removed_by_moderation &&
            book.find("c-1")->removal_case_id == "case-9",
        "removal not recorded with its case");
  check(book.remove_by_moderation("c-1", "case-10") == ClipError::not_available,
        "removed twice");
  check(book.delete_by_owner("c-1", "p-1") == ClipError::not_available,
        "owner rewrote a moderation removal");
  check(*book.lock_session_evidence("s-1") == 0, "lock suspended a dead clip");
  check(*book.unlock_session_evidence("s-1") == 0, "unlock revived a dead clip");
  check(book.find("c-1")->state == ClipState::removed_by_moderation &&
            book.find("c-2")->state == ClipState::deleted_by_owner,
        "lock cycle changed a final state");
  check(book.active_count("p-1", now) == 0, "dead clips counted active");

  // Per-owner cap.
  for (std::size_t i = 0; i < kActiveClipsPerOwner; ++i) {
    check(book.create("cap-" + std::to_string(i), "s-1", "p-2", 1000, 1100,
                      ClipVisibility::owner_only, now) == ClipError::none,
          "clip under cap refused");
  }
  check(book.create("cap-over", "s-1", "p-2", 1000, 1100, ClipVisibility::owner_only, now) ==
            ClipError::owner_clip_limit,
        "owner clip cap not enforced");
  check(book.active_count("p-2", now) == kActiveClipsPerOwner, "active count wrong");

  // Expiry follows the ring, and evidence outlives it.
  check(book.register_session(recording("s-2", recorded)) == ClipError::none,
        "second session refused");
  check(book.create("k-1", "s-2", "p-1", 1000, 1100, ClipVisibility::everyone, now) ==
            ClipError::none,
        "s-2 clip refused");
  check(book.can_view("k-1", "p-7", false, expiry - 1) == ClipError::none,
        "clip expired early");
  check(book.can_view("k-1", "p-7", false, expiry) == ClipError::expired,
        "clip outlived its ring");
  check(book.set_visibility("k-1", "p-1", ClipVisibility::friends, expiry) ==
            ClipError::expired,
        "expired clip visibility changed");
  check(book.active_count("p-2", expiry) == 0, "expired clips counted active");
  check(*book.lock_session_evidence("s-2") == 1, "s-2 lock did not suspend k-1");

  const std::size_t before = book.size();
  check(before == kActiveClipsPerOwner + 3, "unexpected clip count before sweep");
  check(book.sweep(expiry - 1).empty(), "sweep erased before retention");
  const auto erased = book.sweep(expiry);
  check(erased.size() == kActiveClipsPerOwner + 2, "sweep did not erase every s-1 clip");
  check(book.size() == 1 && book.find("k-1") != nullptr,
        "evidence-locked clip was erased by retention");
  check(*book.unlock_session_evidence("s-2") == 1, "s-2 unlock failed");
  const auto late = book.sweep(expiry);
  check(late.size() == 1 && late[0] == "k-1" && book.size() == 0,
        "clip not erased after the lock lifted");

  check(name(ClipVisibility::everyone) == "everyone" &&
            name(ClipState::suspended_evidence_lock) == "suspended_evidence_lock" &&
            name(ClipError::evidence_locked) == "evidence_locked",
        "enum names wrong");

  std::cout << "MOD-11 replay clip sharing passed\n";
}
