// MOD-11: replay clip sharing (plan 02, "ADD replay clip sharing").
//
// A clip is a tick-range reference into a recorded session (spec 10 replay
// rings), not a second copy. It names the source blob by CID and can never be
// edited. It expires with the ring it points at (30 days, legal Data-Map).
//
// Evidence takes priority over sharing: a session locked as case evidence
// cannot be clipped, and clips already cut from it are suspended while the
// lock holds. Clips never carry economy or inventory fields (DPIA) or the
// moderator suspect overlay.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::mod {

inline constexpr bool kClipEditable = false;
inline constexpr bool kClipIncludesEconomyFields = false;
inline constexpr bool kClipIncludesModeratorOverlay = false;

// Spec 10 / Data-Map: replay rings are retained 30 days.
inline constexpr std::uint64_t kReplayRetention = 30ull * 24ull * 60ull * 60ull;
// Assumed bounds: the plan names the feature only.
inline constexpr std::uint32_t kClipMinTicks = 30;
inline constexpr std::uint32_t kClipMaxTicks = 1800;
inline constexpr std::size_t kActiveClipsPerOwner = 50;

enum class ClipVisibility : std::uint8_t { owner_only, friends, everyone };

enum class ClipState : std::uint8_t {
  live,
  deleted_by_owner,
  removed_by_moderation,
  suspended_evidence_lock,
};

[[nodiscard]] inline std::string_view name(ClipVisibility visibility) {
  switch (visibility) {
    case ClipVisibility::owner_only: return "owner_only";
    case ClipVisibility::friends: return "friends";
    case ClipVisibility::everyone: return "everyone";
  }
  return "unknown";
}

[[nodiscard]] inline std::string_view name(ClipState state) {
  switch (state) {
    case ClipState::live: return "live";
    case ClipState::deleted_by_owner: return "deleted_by_owner";
    case ClipState::removed_by_moderation: return "removed_by_moderation";
    case ClipState::suspended_evidence_lock: return "suspended_evidence_lock";
  }
  return "unknown";
}

// What the authority knows about a flushed replay recording.
struct SessionRecording {
  std::string session_id;
  std::string game_id;
  std::string source_cid;  // content address of the R2 replay blob
  std::set<std::string> participants;
  std::uint64_t first_tick = 0;
  std::uint64_t last_tick = 0;
  std::uint64_t recorded_at = 0;
  bool evidence_locked = false;
};

struct Clip {
  std::string id;
  std::string session_id;
  std::string game_id;
  std::string source_cid;
  std::string owner_id;
  std::uint64_t start_tick = 0;
  std::uint64_t end_tick = 0;  // exclusive
  ClipVisibility visibility = ClipVisibility::owner_only;
  ClipState state = ClipState::live;
  std::uint64_t created_at = 0;
  std::uint64_t expires_at = 0;
  std::uint64_t view_count = 0;
  std::optional<std::string> removal_case_id;

  [[nodiscard]] std::uint64_t ticks() const { return end_tick - start_tick; }
  [[nodiscard]] bool expired(std::uint64_t now) const { return now >= expires_at; }
};

enum class ClipError : std::uint8_t {
  none,
  empty_id,
  empty_game,
  empty_cid,
  no_participants,
  invalid_ticks,
  duplicate_session,
  unknown_session,
  duplicate_clip,
  unknown_clip,
  not_participant,
  out_of_range,
  too_short,
  too_long,
  recording_expired,
  evidence_locked,
  owner_clip_limit,
  not_owner,
  not_available,
  not_permitted,
  expired,
  empty_case,
};

[[nodiscard]] inline std::string_view name(ClipError error) {
  switch (error) {
    case ClipError::none: return "none";
    case ClipError::empty_id: return "empty_id";
    case ClipError::empty_game: return "empty_game";
    case ClipError::empty_cid: return "empty_cid";
    case ClipError::no_participants: return "no_participants";
    case ClipError::invalid_ticks: return "invalid_ticks";
    case ClipError::duplicate_session: return "duplicate_session";
    case ClipError::unknown_session: return "unknown_session";
    case ClipError::duplicate_clip: return "duplicate_clip";
    case ClipError::unknown_clip: return "unknown_clip";
    case ClipError::not_participant: return "not_participant";
    case ClipError::out_of_range: return "out_of_range";
    case ClipError::too_short: return "too_short";
    case ClipError::too_long: return "too_long";
    case ClipError::recording_expired: return "recording_expired";
    case ClipError::evidence_locked: return "evidence_locked";
    case ClipError::owner_clip_limit: return "owner_clip_limit";
    case ClipError::not_owner: return "not_owner";
    case ClipError::not_available: return "not_available";
    case ClipError::not_permitted: return "not_permitted";
    case ClipError::expired: return "expired";
    case ClipError::empty_case: return "empty_case";
  }
  return "unknown";
}

class ClipBook {
 public:
  ClipError register_session(SessionRecording recording) {
    if (recording.session_id.empty()) return ClipError::empty_id;
    if (recording.game_id.empty()) return ClipError::empty_game;
    if (recording.source_cid.empty()) return ClipError::empty_cid;
    if (recording.participants.empty()) return ClipError::no_participants;
    if (recording.first_tick >= recording.last_tick) return ClipError::invalid_ticks;
    if (sessions_.count(recording.session_id) != 0) return ClipError::duplicate_session;
    const std::string key = recording.session_id;
    sessions_.emplace(key, std::move(recording));
    return ClipError::none;
  }

  ClipError create(std::string_view clip_id, std::string_view session_id,
                   std::string_view owner_id, std::uint64_t start_tick,
                   std::uint64_t end_tick, ClipVisibility visibility,
                   std::uint64_t now) {
    if (clip_id.empty()) return ClipError::empty_id;
    const auto session_it = sessions_.find(std::string(session_id));
    if (session_it == sessions_.end()) return ClipError::unknown_session;
    const SessionRecording& session = session_it->second;
    if (session.participants.count(std::string(owner_id)) == 0) {
      return ClipError::not_participant;
    }
    if (session.evidence_locked) return ClipError::evidence_locked;
    if (now >= session.recorded_at + kReplayRetention) return ClipError::recording_expired;
    if (start_tick >= end_tick) return ClipError::invalid_ticks;
    if (start_tick < session.first_tick || end_tick > session.last_tick) {
      return ClipError::out_of_range;
    }
    const std::uint64_t length = end_tick - start_tick;
    if (length < kClipMinTicks) return ClipError::too_short;
    if (length > kClipMaxTicks) return ClipError::too_long;
    if (clips_.count(std::string(clip_id)) != 0) return ClipError::duplicate_clip;
    if (active_count(owner_id, now) >= kActiveClipsPerOwner) {
      return ClipError::owner_clip_limit;
    }

    Clip clip;
    clip.id.assign(clip_id);
    clip.session_id = session.session_id;
    clip.game_id = session.game_id;
    clip.source_cid = session.source_cid;
    clip.owner_id.assign(owner_id);
    clip.start_tick = start_tick;
    clip.end_tick = end_tick;
    clip.visibility = visibility;
    clip.created_at = now;
    clip.expires_at = session.recorded_at + kReplayRetention;
    const std::string key = clip.id;
    clips_.emplace(key, std::move(clip));
    return ClipError::none;
  }

  ClipError set_visibility(std::string_view clip_id, std::string_view owner_id,
                           ClipVisibility visibility, std::uint64_t now) {
    Clip* clip = find_mut(clip_id);
    if (clip == nullptr) return ClipError::unknown_clip;
    if (clip->owner_id != owner_id) return ClipError::not_owner;
    if (clip->state != ClipState::live) return ClipError::not_available;
    if (clip->expired(now)) return ClipError::expired;
    clip->visibility = visibility;
    return ClipError::none;
  }

  ClipError delete_by_owner(std::string_view clip_id, std::string_view owner_id) {
    Clip* clip = find_mut(clip_id);
    if (clip == nullptr) return ClipError::unknown_clip;
    if (clip->owner_id != owner_id) return ClipError::not_owner;
    if (clip->state == ClipState::deleted_by_owner ||
        clip->state == ClipState::removed_by_moderation) {
      return ClipError::not_available;
    }
    clip->state = ClipState::deleted_by_owner;
    return ClipError::none;
  }

  // Asset removal is a moderation action (spec 10) and needs the case that
  // carried the two votes. This book does not count votes; it only refuses a
  // removal that names no case.
  ClipError remove_by_moderation(std::string_view clip_id, std::string_view case_id) {
    Clip* clip = find_mut(clip_id);
    if (clip == nullptr) return ClipError::unknown_clip;
    if (case_id.empty()) return ClipError::empty_case;
    if (clip->state == ClipState::removed_by_moderation) return ClipError::not_available;
    clip->state = ClipState::removed_by_moderation;
    clip->removal_case_id = std::string(case_id);
    return ClipError::none;
  }

  // Locks a session as case evidence and suspends its live clips. Returns the
  // number of clips suspended, or nullopt for an unknown session.
  std::optional<std::size_t> lock_session_evidence(std::string_view session_id) {
    const auto it = sessions_.find(std::string(session_id));
    if (it == sessions_.end()) return std::nullopt;
    it->second.evidence_locked = true;
    std::size_t suspended = 0;
    for (auto& entry : clips_) {
      Clip& clip = entry.second;
      if (clip.session_id == session_id && clip.state == ClipState::live) {
        clip.state = ClipState::suspended_evidence_lock;
        ++suspended;
      }
    }
    return suspended;
  }

  // Lifts the lock and restores only clips this lock suspended. Deleted and
  // moderation-removed clips stay gone.
  std::optional<std::size_t> unlock_session_evidence(std::string_view session_id) {
    const auto it = sessions_.find(std::string(session_id));
    if (it == sessions_.end()) return std::nullopt;
    it->second.evidence_locked = false;
    std::size_t restored = 0;
    for (auto& entry : clips_) {
      Clip& clip = entry.second;
      if (clip.session_id == session_id &&
          clip.state == ClipState::suspended_evidence_lock) {
        clip.state = ClipState::live;
        ++restored;
      }
    }
    return restored;
  }

  // `viewer_is_friend` is resolved by the social service before this call.
  [[nodiscard]] ClipError can_view(std::string_view clip_id, std::string_view viewer_id,
                                   bool viewer_is_friend, std::uint64_t now) const {
    const Clip* clip = find(clip_id);
    if (clip == nullptr) return ClipError::unknown_clip;
    if (clip->state != ClipState::live) return ClipError::not_available;
    if (clip->expired(now)) return ClipError::expired;
    if (clip->owner_id == viewer_id) return ClipError::none;
    switch (clip->visibility) {
      case ClipVisibility::owner_only: return ClipError::not_permitted;
      case ClipVisibility::friends:
        return viewer_is_friend ? ClipError::none : ClipError::not_permitted;
      case ClipVisibility::everyone: return ClipError::none;
    }
    return ClipError::not_permitted;
  }

  ClipError record_view(std::string_view clip_id, std::string_view viewer_id,
                        bool viewer_is_friend, std::uint64_t now) {
    const ClipError allowed = can_view(clip_id, viewer_id, viewer_is_friend, now);
    if (allowed != ClipError::none) return allowed;
    find_mut(clip_id)->view_count += 1;
    return ClipError::none;
  }

  // Erases clips whose ring retention has passed. Clips of an evidence-locked
  // session are kept until the lock lifts. Returns erased ids in id order.
  [[nodiscard]] std::vector<std::string> sweep(std::uint64_t now) {
    std::vector<std::string> erased;
    for (auto it = clips_.begin(); it != clips_.end();) {
      const Clip& clip = it->second;
      const auto session = sessions_.find(clip.session_id);
      const bool locked = session != sessions_.end() && session->second.evidence_locked;
      if (clip.expired(now) && !locked) {
        erased.push_back(clip.id);
        it = clips_.erase(it);
      } else {
        ++it;
      }
    }
    return erased;
  }

  [[nodiscard]] const Clip* find(std::string_view clip_id) const {
    const auto it = clips_.find(std::string(clip_id));
    return it == clips_.end() ? nullptr : &it->second;
  }

  [[nodiscard]] const SessionRecording* find_session(std::string_view session_id) const {
    const auto it = sessions_.find(std::string(session_id));
    return it == sessions_.end() ? nullptr : &it->second;
  }

  // Live or suspended, and not yet expired.
  [[nodiscard]] std::size_t active_count(std::string_view owner_id,
                                         std::uint64_t now) const {
    std::size_t n = 0;
    for (const auto& entry : clips_) {
      const Clip& clip = entry.second;
      const bool active = clip.state == ClipState::live ||
                          clip.state == ClipState::suspended_evidence_lock;
      if (clip.owner_id == owner_id && active && !clip.expired(now)) ++n;
    }
    return n;
  }

  [[nodiscard]] std::size_t size() const { return clips_.size(); }

 private:
  Clip* find_mut(std::string_view clip_id) {
    const auto it = clips_.find(std::string(clip_id));
    return it == clips_.end() ? nullptr : &it->second;
  }

  std::map<std::string, SessionRecording> sessions_;
  std::map<std::string, Clip> clips_;
};

}  // namespace poko::mod
