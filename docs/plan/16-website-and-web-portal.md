# 16 — Website, Web Portal & Developer Console Plan

**Goal:** Build the official **PokoX Website & Web Portal** so players can download the game safely, view live server status, and creators/moderators can manage releases, API keys, and appeals.

*(Note: Backend primitives already exist in `server/ops/` and `server/publishing/`: `pokox_ops_capacity_page_test`, `pokox_ops_news_test`, `pokox_ops_support_tickets_test`, `pokox_publishing_developer_api_keys_test`, `pokox_publishing_client_latest_test`, `pokox_publishing_installer_mirror_test`, `pokox_studio_revenue_dashboard_test`.)*

---

## 1. Public Website Pages (Unauthenticated)

1. **Home Feed (`/home`, `/` redirects to `/home`):**
   - `Friends` row with live presence, `Recommended For You`, `Up-and-Coming`, `Continue`, and populated category shelves (empty categories hidden).
2. **Game Catalog & Play Launcher (`/games`, `/games/[word]`):**
   - Browse published games by **Word** (`3–24` chars), inspect live slot CCU (`20` cap), creator info, and artwork.
   - **Roblox-style Web Launch (`pokox://`):** Clicking **Play** requests a launch handle and opens `pokox://play/<word>` with a clean loading modal and `/download` fallback (no raw URI or `.exe` jargon shown in UI).
   - *Security rule:* `pokox://` URLs carry only the launch handle / `word` or `invite` ID—never auth tokens or session secrets.
3. **Marketplace (`/store`), Avatar (`/avatar`), Inventory (`/inventory`), Communities (`/communities`), Social (`/social`), Messages (`/messages`):**
   - **Marketplace (`/store`)** serves avatar items (`Accessories`, `Clothing`); Studio assets (`Models`, `Audio`) live separately in **Creator Store (`/app/studio/assets`)**.
4. **Download & Checksums (`/download`):**
   - Serves the latest signed `PokoX-Win64.zip` / installer and `app-release.apk` from `client_latest` / `installer_mirror` (`PUB-07`).
   - Displays **SHA-256 checksums** and install instructions (labels unhosted builds clearly as install guides).
5. **Live Server Status & Capacity (`/status`):**
   - Powered by `server/ops/capacity_page` (`pokox_ops_capacity_page_test`): shows active regions, online CCU vs platform cap (`20` per slot), and 30-day uptime history.
6. **Docs, Terms & Privacy (`/docs`, `/legal/*`, `/terms`, `/privacy`, `/dmca`):**
   - Creator Mute language guide, `.pkx`/`.pkb` reference, Terms of Service, Privacy Policy, and DMCA/Takedown contact (`release_registry`).

## 2. Authenticated Player & Creator Portal (`/app`)

- **Authentication (`/login`):** Firebase Auth (`idn`) with `HttpOnly; Secure; SameSite=Lax` session cookies + CSRF protection + hCaptcha.
- **Player Account (`/app`, `/app/settings`, `/app/wallet`, `/app/tickets`):**
  - Profile with 3D avatar preview, favorites, friends, communities, badges; appearance/privacy/account settings; Pokoins balance & ledger (`Summary` / `Incoming` / `Outgoing` tabs); support tickets.
- **Creator Dashboard (`/app/studio`, `/app/studio/assets`, `/app/studio/keys`, `/app/studio/releases`, `/app/studio/games/[word]`):**
  - Manage **Developer API Keys** with scoped permissions, **Creator Store** assets, submission status (`PUB-03`), and release history (`PUB-07`).
- **Moderator Console (`/app/mod`):**
  - Restricted to `Step-Up` authenticated moderators; review flagged replay clips (`pokox_mod_replay_clips_test`), cast 2-moderator approvals (`G13`), and inspect immutable audit logs.

## 3. Technical Stack & Security Requirements

- **Stack:** TypeScript + Next.js (App Router, `frontend/`) deployed to **Cloudflare Workers with Static Assets (`@opennextjs/cloudflare`)**, routing API calls through `control-plane-proxy.ts` to **`backend/workers/control/`** (do not add parallel `pg` stores or bundled SQL migrations inside `frontend/`).
- **Visual System:** Dark neutral Foundation-inspired design system matching modern Roblox (`#121215`–`#272930` surfaces, `#335fff` primary/Play accent, flat `8px`-radius cards with zero drop shadows, shadows reserved strictly for floating popovers/modals, `40px` fixed header, `40px` tabs, `40×24px` toggles, `100ms linear` micro-interactions, `Plus Jakarta Sans` + `Space Grotesk`, full Light mode via `[data-theme='light']`).
- **Security baseline (per [`15-security-threat-model-and-tests.md`](15-security-threat-model-and-tests.md)):**
  - Strict `Content-Security-Policy`, `HSTS`, `X-Frame-Options: DENY`, `nosniff`.
  - Rate limiting on login, API key creation, and support ticket submission.
  - Zero client-side secrets; all downloads served over HTTPS with SRI/SHA-256 verification.
