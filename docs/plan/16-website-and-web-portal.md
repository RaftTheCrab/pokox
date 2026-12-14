# 16 — Website, Web Portal & Developer Console Plan

**Goal:** Build the official **PokoX Website & Web Portal** so players can download the game safely, view live server status, and creators/moderators can manage releases, API keys, and appeals.

*(Note: Backend primitives already exist in `server/ops/` and `server/publishing/`: `pokox_ops_capacity_page_test`, `pokox_ops_news_test`, `pokox_ops_support_tickets_test`, `pokox_publishing_developer_api_keys_test`, `pokox_publishing_client_latest_test`, `pokox_publishing_installer_mirror_test`, `pokox_studio_revenue_dashboard_test`.)*

---

## 1. Public Website Pages (Unauthenticated)

1. **Landing Page (`/`):**
   - Clear pitch, featured games (**Slice A (*Poko Bakery*)** and **Slice B (*Poko Playground*)**), and one-click **Download for Windows** / **Download for Android** buttons.
2. **Game Catalog & Play Launcher (`/games`, `/games/[word]`):**
   - Browse published games by **Word** (`3–24` chars), inspect live slot CCU (`20` cap), creator info, and screenshots.
   - **Roblox-style Web Launch (`pokox://`):** Clicking **Play in PokoX** triggers `pokox://play/<word>` (or `pokox://join/<invite>`) to open `pokox.exe` / Android app directly, with a fallback prompt to `/download` if the client is not installed or hasn't self-registered `HKCU\Software\Classes\pokox` yet.
   - *Security rule:* `pokox://` URLs carry only the `word` or `invite` ID—never auth tokens or session secrets.
3. **Download & Checksums (`/download`):**
   - Serves the latest signed `PokoX-Win64.zip` / installer and `app-release.apk` from `client_latest` / `installer_mirror` (`PUB-07`).
   - Displays **SHA-256 checksums** and release notes (`news_test.cpp`) so users can verify downloads.
4. **Live Server Status & Capacity (`/status`):**
   - Powered by `server/ops/capacity_page` (`pokox_ops_capacity_page_test`): shows active regions, online CCU vs platform cap (`20` per slot), and incident banners.
5. **Docs, Terms & Privacy (`/docs`, `/legal/*`, `/terms`, `/privacy`):**
   - Creator Mute language guide, `.pkx`/`.pkb` reference, Terms of Service, Privacy Policy, and DMCA/Takedown contact (`release_registry`).

## 2. Authenticated Player & Creator Portal (`/app`)

- **Authentication:** Firebase Auth (`idn`) with `HttpOnly; Secure; SameSite=Lax` session cookies + CSRF protection.
- **Player Account:**
  - View Pokoin balance, transaction history, cross-game achievements (`pokox_identity_cross_game_achievements_test`), and linked devices / step-up trust status (`G5`).
  - Submit & track support tickets (`pokox_ops_support_tickets_test`).
- **Creator Dashboard (`/app/studio`):**
  - Manage **Developer API Keys** (`pokox_publishing_developer_api_keys_test`) with scoped permissions (`games_read`, `publish_submit`).
  - View submission status (`PUB-03`), release history (`PUB-07`), revenue share dashboard (`pokox_studio_revenue_dashboard_test`), and takedown appeals (`MOD-05`).
- **Moderator Console (`/app/mod`):**
  - Restricted to `Step-Up` authenticated moderators; review flagged replay clips (`pokox_mod_replay_clips_test`), cast 2-moderator approvals (`G13`), and inspect immutable audit logs.

## 3. Technical Stack & Security Requirements

- **Stack:** TypeScript + Next.js (App Router) deployed to **Cloudflare Workers with Static Assets (`@opennextjs/cloudflare`)** (or standalone Node), backed by `backend/workers/` + `server/ops` & `server/publishing` services.
- **Visual System:** Web-native 2008 classic desktop bevel/gloss aesthetic matching `poko-shell` (`PokoBevelButton`, `PokoGlossPanel`, `PokoTabStrip`, `PokoCard`, `PokoBadge`).
- **Security baseline (per [`15-security-threat-model-and-tests.md`](15-security-threat-model-and-tests.md)):**
  - Strict `Content-Security-Policy`, `HSTS`, `X-Frame-Options: DENY`, `nosniff`.
  - Rate limiting on login, API key creation, and support ticket submission.
  - Zero client-side secrets; all downloads served over HTTPS with SRI/SHA-256 verification.
