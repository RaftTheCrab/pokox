# 10 — V1.0 Moderation, Trust & Safety (`G13`, `MOD-05`)

**Goal:** Ensure user-generated games/scenes, player chat/names, and economy actions are safe, auditable, and resistant to single-moderator abuse.

## 1. Existing Verified Foundation
- `server/moderation/` (`pokox_mod_game_trust_test`, `pokox_mod_replay_clips_test`)
- `server/publishing/` (`pokox_publish_release_registry_test`, `pokox_publish_review_routing_test`, `pokox_publish_submission_test`)
- `server/identity/` (`pokox_identity_step_up_test`, `pokox_identity_cross_game_achievements_test`)

## 2. V1.0 Completion Plan

### 2.1 Two-Moderator Approval & Immutable Audit (`G13`)
- High-impact actions (game takedown, creator ban, treasury adjustment) require **two distinct authenticated moderator approvals** (`step_up` key verified) before state mutates.
- Every moderation decision appends an immutable `AuditEvent` (`actor_id`, `action`, `reason`, `timestamp`); repeated/duplicate takedowns fail closed (`TakedownError::already_taken_down`).

### 2.2 Complete `MOD-05` & Replay Clip Evidence
- Finish `MOD-05` (moderator appeal & review queue routing) connecting `poko_mod_appeal` and `poko_mod_replay_clips` to live server endpoints:
  - Players can flag a match/scene; the host attaches the last `N` ticks of deterministic inputs (`replay_clips`) so moderators can replay the exact incident deterministically.
  - Creators can submit one appeal per takedown with `review_routing` tier escalation.

### 2.3 Trust Tiers (`G5`) & Anti-Abuse
- New devices start at `Untrusted` / `Basic` trust; reaching `Device` trust (required for publishing, trading, and moderator actions) requires `step_up` verification.
- Kill-switch (`old/idn-07-kill-switch-test.md`) and key rotation (`old/idn-08-key-rotation-drill.md`) remain wired and tested before public launch.
