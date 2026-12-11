# 20 — Legal, Privacy, Data Retention & Third-Party Compliance

**Goal:** Ensure PokoX V1.0 and the Web Portal comply with privacy laws, creator IP/DMCA rules, and open-source licenses before public launch.

## 1. Data Minimization & Privacy

- **Zero PII on game plane:** `TicketSigner` tickets (`allocator.hpp`) and UDP/WS game frames carry only `session_id`, `slot_id`, `nonce`, and `version`—never emails, real names, or IPs.
- **Account deletion & export:** Support full user-initiated account deletion (anonymizing `user_id` in immutable audit logs while preserving double-entry ledger conservation).
- **Minor safety / Age-gating:** Enforce age-appropriate defaults (chat/UGC filters, no unverified direct trading for under-age accounts).
- **Web cookies:** Use strictly necessary `HttpOnly; Secure; SameSite=Lax` session cookies; zero third-party ad trackers.

## 2. Terms of Service, UGC & DMCA Takedown

- **Creator Terms:** Creators retain IP for uploaded `.pkx`/`.pmes`/`.mute` content while granting PokoX a hosting/distribution license.
- **DMCA / Takedown Flow (`server/publishing/takedown.cpp`, `release_registry`):**
  - Verified takedowns mark the release `taken_down`, block `resolve_live`, `resolve_latest`, `publish`, and `rollback`, append an immutable `AuditEvent`, and notify the creator with `reason` + appeal path (`MOD-05`).

## 3. Third-Party Open-Source License Notices (`NOTICE.txt`)

Ship a generated `NOTICE.txt` / `LICENSES/` folder in Windows ZIPs, Android "About" screen, and Web `/licenses` covering:
- **SDL3** (zlib license)
- **egui / eframe / wgpu** (MIT / Apache-2.0)
- **musl math kernels** (`mute/third_party/musl_math/`, MIT)
- **Diligent / Vulkan / Dear ImGui** (when enabled, Apache-2.0 / MIT)
- **Noto Sans / DejaVu Sans Mono** fonts (`assets/fonts/`, OFL / Bitstream Vera)
