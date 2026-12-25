# Full Re-plan — 2026-12-15: from tested components to a working platform

This document re-plans the entire platform effort. It supersedes the *ordering* in
`production-roadmap.md` (that document's deploy/CI detail stays useful) and re-sequences
the `D22-*` and `V1-*` waves around one principle: **integration before surface**.

## Why a re-plan

Audit of this repo, 2026-12-15, evidence gathered live:

| Fact | Evidence |
|---|---|
| 255/255 C++ tests pass on `main` | live `ctest` run, `build-win-sdl-shl`, exit 0 |
| Server protocol stack is real and tested | server README: 137/137; UDP+WS, HMAC tickets, ChaCha20-Poly1305, replay gates |
| The demo client cannot reach the host | `demo_window.cpp` has no `SessionClient` |
| The host still serves one cube pair | `kDemoSchemaText` has no `p1..p4` fields |
| The demo ships a wireframe box | `demo_window.cpp` does not decode `assets/characters/Poko.pmes` |
| Identity is in-memory | server README: "in-memory until the Postgres wave" |
| The portal catalog is a fixture | two games, no live player-count feed |
| Android has no reproducible build | no Gradle wrapper in `client/android` |
| The D22 demo wave never ran | zero commits reference `D22-*` |

The components are tested; the platform is not integrated. Work since 2026-12-11 added
surface (UI, specs 18–31, docs) to a core loop that no user has ever played end to end.
This re-plan stops adding surface until that loop works.

## Principles

1. **Every phase ends with something a person can touch** — a session, a download, a
   message, a purchase. No phase ends only in tests.
2. **Integration before expansion.** New engine, language, or portal surface waits until
   the phases below land, except where a phase names it.
3. **Honest data only.** No simulated chat, fixture catalogs, or placeholder labels in any
   phase exit — a phase that cannot make something real says so and shrinks.
4. **Queue discipline unchanged.** One row = one behavior change = one PR = one test.
   Main builds and all tests pass at every commit.
5. **Exit tests are run by someone who did not write the code** where a second person (or
   agent session) is available; otherwise by scripted probe, not by memory.

## Phase map

### P0 — Two players, one world (multiplayer integration)
The wave that never ran, executed as written:
`D22-03a/b` (schema `p1..p4` preserving field ids 1–2; slot-to-client ownership in
`HostServer`), `D22-04a/b/c` (non-blocking `SessionClient` in `demo_window.cpp`, 30 Hz
input throttle, remote-slot rendering, reconnect on socket drop). `D22-02a` (Poko mesh
decode) rides along — it is small and removes the most visible placeholder.

**Exit:** two demo windows on one host move independently, share a score, and a killed
socket auto-recovers seat and score; the soak probe still reports 0 errors.
**Size:** days, not weeks — both halves exist and pass their tests separately.

### P1 — Friends can play (reachability + packaging)
TLS reverse proxy (Caddy) in front of the host's `--ws-port`; `deploy/deploy.sh` to the
VPS; `Play.bat` zero-CLI launcher; CPack ZIP carries the mesh and launcher; the portal
`/download` page links the real ZIP.

**Exit:** a friend outside the LAN double-clicks Play and is in a live session with Jacob
within two minutes, no README, no CLI flags.
**Depends on:** P0.

### P2 — Accounts survive restarts (persistence)
Postgres behind the existing identity interfaces (the code was shaped for this). Social
data (friends, profiles) moves to the same store. Decision to make early and in writing:
Firebase stays the identity provider, the PokoX account row is canonical — this is what
IDN-01 already specifies, and it lets the portal's Firebase session and the game's
`SIGNIN` resolve to the same account.

**Exit:** kill -9 the host; accounts and friend lists survive. Portal login and game
sign-in resolve the same PokoX account.
**Depends on:** P1 (a deployed host makes persistence testable where it matters).

### P3 — The platform is social for real
Presence and chat over the host's existing WebSocket plane — the transport is already
built and tested. The portal's simulated chat panel is replaced with a real channel.
Friend presence uses the matchmaker's slot registry.

**Exit:** a message typed in the portal appears for a player in-game, and a message sent
in-game appears in the portal.
**Depends on:** P2 (chat that forgets itself is not chat).

### P4 — Content is real
A game registry replaces the two-game fixture; the matchmaker lists real hosts; the
engine's RHI gets connected to the GPU far enough to render real scenes (the CPU render
skeleton exists); a written decision on the Mute sandbox — required before any creator
code runs on the host.

**Exit:** clicking Join on a registered game in the portal puts the player into a live
session of that game.
**Depends on:** P3.

### P5 — Economy and creators
Exchange, cosmetics and the ledger go live behind the fraud/wash-trade tests that already
exist in `server/economy`. Studio gets a publish path. Moderation hooks land with the
first real user-generated content.

**Exit:** a creator publishes a scene; a player buys a cosmetic and the ledger survives a
restart.
**Depends on:** P4.

### P6 — Production hardening (V1 RC)
Load test at ≥100 concurrent sessions; anti-DDoS edge per spec 27; the PENT-01..07
pentest wave; CI matrix expanded to MSVC + GCC + ASan; signed client releases; a Gradle
wrapper so Android builds are reproducible; observability and log rotation on the host.

**Exit:** the V1 RC checklist in `14-v1-release-and-ops-runbook.md` reads green.
**Depends on:** P5.

## Explicitly deferred (until P2 lands, then revisited)

- Full Mute language beyond the P4 sandbox decision (lexer/parser/VM subset stays as is).
- Engine breadth: audio, animation, anything render does not need for P4.
- V2 cross-play and payouts (specs 31).
- Portal visual polish of any kind.
- New specification documents. The spec library is ahead of the code; let it wait there.

## Risks

- **The laptop is the build and deploy machine.** P1's VPS reduces, but does not remove,
  the single point of failure. Back up the ticket secret and Postgres volume off-machine.
- **Identity unification (P2) touches portal auth.** Small if decided early and in
  writing; expensive if drifted into. Decide it in the first week of P2.
- **Agent tooling latency.** Long builds/tests must run as background tasks with polling;
  synchronous calls time out. Documented 2026-12-15.
- **Scope creep.** The 37 legacy queue rows with no codebase presence stay folded into the
  phases above or stay deferred. Nothing revives them on its own.

## Immediate next actions

1. Draft and sign a work order for P0 (schema, slot ownership, client wiring, two-client
   live proof as acceptance criteria).
2. In parallel, two cheap unblocks: commit a Gradle wrapper for `client/android`, and
   draft the Caddy TLS config for P1.
