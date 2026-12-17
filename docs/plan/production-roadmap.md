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

---

## From demo to real users (OD-2 extension, 2026-12-14)

The sections above order the work by what unlocks what. Real users change the order: the biggest
unknown is no longer infrastructure, it is whether a real multiplayer session works end to end.
Until that is verified, everything else is decoration on an unproven core.

### Phase 0 - Verify end-to-end multiplayer sessions (do this first)

- **Current state:** unverified. The frontend launches games via the `pokox:` protocol
  (`lib/launcher/protocol.ts`) into the native shell; the C++ `server/host` and engine exist, but no
  documented, repeatable proof exists that two clients join the same world, see each other, and stay
  synchronized. Catalog `playing: null` reflects that no live capacity feed exists.
- **Why first:** every production decision (server hosting, persistence, chat) assumes sessions work.
  If they do not, the fix is engine/server work that invalidates the rest of this plan.
- **Blocker:** none - this is a verification task, not a build task.
- **First steps:** (1) run the C++ server host locally, launch Poko Bakery in two shells (Windows +
  Android if available), and record whether both players appear in-world; (2) script a repeatable
  smoke check (two clients, one world, 60 seconds, positions exchanged) so it can run per-release;
  (3) write the result into this roadmap before touching anything below.

### Phase 1 - Deployed frontend (was section 4)

- **Current state:** unchanged - OpenNext/wrangler config exists; `cf:deploy` unauthenticated.
- **Order note:** deploy after Phase 0 passes. A deployed portal pointing at unverified sessions
  produces bad first impressions, not feedback.
- **First steps:** as section 4, plus: decide the production session-secret home (`wrangler secret`),
  set `NODE_ENV=production` cookie flags, and point a staging URL at it before any public link exists.

### Phase 2 - Server-persisted accounts and social (extends section 5)

- **Current state:** accounts, wallet, avatar, inventory, and friends all live in signed cookies -
  they exist per-device only. Real users on a new device see nothing.
- **Why after deploy:** persistence needs a server-side store whose schema should be settled by real
  usage patterns from the staging deploy, not guessed now.
- **First steps:** stand up the store (SQLite on the C++ server host is the smallest honest step),
  keep every existing API contract identical (`/api/auth/session`, `/api/player/*`), and migrate
  cookie-backed reads to server reads behind those routes so no client code changes.

### Phase 3 - Real chat and presence (completes section 5)

- **Current state:** `GameChatPanel` is a simulated feed; no WebSocket anywhere.
- **Transport decision:** WebSocket on the existing C++ `server/host` vs a separate realtime service.
  Recommendation: on the C++ host first - one deployable, presence comes free from session state, and
  a separate service is justified only when chat load outgrows game sessions.
- **First steps:** presence endpoint (who is in which world) before chat messages; keep the
  `GameChatPanel` data-source seam as the swap point; rate-limit and add moderation hooks before
  opening chat to strangers.

### Updated dependency chain

Phase 0 (verify sessions) unlocks everything; 1 (deploy) gates 2 (persistence) which gates 3
(chat/presence). Sections 1-3 of the original roadmap (GitHub, CI, signed releases) stay as written:
CI before deploy, signing before distribution beyond testers.

---

## Phase 1 complete (OD-5, 2026-12-17)

The deployed-frontend phase is done: the portal is live on Cloudflare Workers at the staging URL
https://pokox-frontend.beecon.workers.dev (public/custom-domain launch stays a later decision).
Verified 2026-12-17 from outside the laptop:

- Route matrix: `/`, `/home`, `/login`, `/games/bakery`, `/games/playground` all return HTTP 200.
- Login round-trips on the staging domain: signup returns `{"authenticated":true,"user":{...}}`,
  sets the signed `pokox_session` cookie, and a session readback returns the user with wallet
  balance and avatar colors intact.
- Chat transport verified against the deployed P3 host (`wss://raftthecrab-pokox.hf.space/ws`) with
  a raw WebSocket client from outside the laptop: SIGNIN -> `OK SIGNIN u-...`, WATCH -> `OK WATCH`,
  CHAT -> `OK CHAT` followed by the relayed `CHAT <uid> <message>` with host attribution.
  Protocol notes for future probes: the host speaks BINARY frames only (TEXT frames get no reply)
  and sign-in requires an existing account uid.
- Session signing secret lives in a Cloudflare secret, never committed; no secret value appears in
  the repo, logs, or transcripts.

Next per the updated dependency chain: Phase 2 - server-persisted accounts and social.
