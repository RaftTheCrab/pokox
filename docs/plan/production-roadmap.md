# Demo-to-production roadmap

OD-1 · written 2026-12-14 · order: what unlocks what. Every item names its current state (verified against this repo), its blocker, and the first concrete step.

## 1. GitHub hosting of this repo

- **Current state:** `origin` already points at `https://github.com/Raft-The-Crab/pokox.git`, but local `main` is 4 commits ahead of it, and most of the working tree was untracked until the OD-1 branch (`feat/roblox-ui-od1`) started committing `frontend/`.
- **Why it matters first:** push access is what unlocks PRs, CI, and parallel agent work — every later item depends on it.
- **Blocker:** working tree carries a large volume of uncommitted change (deletions across `.mlai/`, `docs/`, `studio/`; modifications across engine and client code) that predates OD-1 and needs a deliberate commit/review decision, plus push credentials on this machine.
- **First step:** `git push origin main` from the repo root after reconciling the 4 unpushed commits and deciding what to do with the deleted/modified scaffolding files; then push `feat/roblox-ui-od1` and open a PR for OD-1.

## 2. CI for frontend and shells

- **Current state:** frontend has `lint`, `typecheck`, `test:unit` (vitest, 18 tests green as of OD-1 D3), `build`, and `test:e2e` scripts in `frontend/package.json`. The Windows client builds via CMake/MSVC (`client/README.md` documents NMake; ninja child-spawn is broken on this machine) with unit tests under `client/windows/**/tests/`. The Android app is Gradle Kotlin (`build.gradle.kts`).
- **Blocker:** no GitHub Actions workflows exist (`.github/` absent) — a consequence of item 1.
- **First step:** add `.github/workflows/frontend.yml` running `npm run lint && npm run typecheck && npm run test:unit && npm run build` in `frontend/` on every PR; then Windows (`cmake --build` + ctest) and Android (`gradle assembleDebug`) jobs, each on a `windows-latest` / `ubuntu-latest` runner respectively.

## 3. Signed releases for Windows and Android

- **Current state:** release scaffolding exists as placeholders — `client/windows/core/patcher/` and the other `core/` modules are `.gitkeep` scaffolds pending implementation; the Android project has a standard debug signing setup only.
- **Blocker:** no code-signing certificate (Windows: OV/ev code-signing cert; Android: upload keystore), and no release versioning scheme agreed.
- **First step:** decide versioning (`v0.1.x` for demo builds), then add a release workflow that builds `client/windows` with NMake and `client/android` with `gradle assembleRelease`, signing with secrets stored in GitHub Actions variables — signing config in `client/android/app/build.gradle.kts` reads from environment.

## 4. Hosting the Next.js frontend

- **Current state:** the repo already carries Cloudflare deployment config for the frontend (`cf:build`, `cf:preview`, `cf:deploy` scripts, OpenNext/wrangler setup in `frontend/`).
- **Blocker:** Cloudflare account/wrangler authentication is not configured on this machine, and environment/secrets management (session signing keys used by `src/lib/auth/signed-cookie.ts`) needs a production home.
- **First step:** `npm run cf:preview` inside `frontend/` against a staging Cloudflare environment; store the signing secret in `wrangler secret` rather than a committed file; then `cf:deploy` to staging.

## 5. Backend hardening

- **Current state:** auth is signed-cookie session based (`frontend/src/app/api/auth/session`, `lib/auth/signed-cookie.ts`); friends live in a signed cookie (`api/player/social`); there is no real-time channel — chat presence on game pages is simulated (`lib/chat.ts`, `GameChatPanel`) and `playing: null` in `lib/data/catalog.ts` means no live player counts by design.
- **Blocker:** a real chat/presence channel needs a transport decision (WebSocket on the `server/host` C++ host vs. a separate realtime service) and moderation hooks before public use.
- **First step:** replace the social cookie store with server-persisted storage behind the same `/api/player/social` contract, then add a WebSocket endpoint on the existing server host for presence, keeping `GameChatPanel`'s data-source seam as the integration point. Rate-limit the public API routes (`api/*`) and add moderation review hooks before opening chat beyond simulated feed.

## Dependency chain

1 unlocks 2; 2 gates 3 (release workflow) and 4 (deploy workflow); 5 is independent after 1 but blocks any public launch.
