# 30 — LiveOps, Seasonal Events, Achievements & Privacy Analytics

**Goal:** Keep PokoX engaging over time with seasonal events, cross-game achievements, and clear telemetry—while respecting player privacy and fairness.

*(Existing primitives: `pokox_ops_seasonal_events_test`, `pokox_ops_news_test`, `pokox_identity_cross_game_achievements_test`.)*

---

## 1. Seasonal Events & News (`server/ops/`)

- **Server-authoritative schedule:** Seasonal events (e.g., Winter Bakery, Spring Arena) are defined by signed UTC start/end timestamps on the backend (`seasonal_events`), never client wall-clock time (prevents clock-cheating).
- **Clean expiry:** Event rewards/cosmetics remain owned in the player's inventory after the event ends; event-only faucets close cleanly at `end_utc`.
- **In-game & Web News (`news`):** `pokox` and `/news` pull cached, signed patch notes and event announcements (`TTL 60 s`).

## 2. Cross-Game Achievements (`server/identity/`)

- Creators can register deterministic achievement triggers in `.mute` / `.pkb` (validated at `PUB-03` publish gate, capped per game to prevent spam).
- Achievements unlock atomically on the server and sync to the player's profile on the Web Portal.

## 3. Privacy-Preserving Product Analytics

- **Tracked aggregates (zero PII):**
  - Crash-free session rate (`Windows`, `Android`).
  - Matchmaking queue wait time (`p50`, `p95`) & reconnect recovery rate (`F-08`).
  - Frame-time buckets (`<16.6 ms`, `16.6–33.3 ms`, `>33.3 ms`) for `G16` monitoring.
- **Forbidden:** No third-party ad SDKs, no cross-app tracking IDs, no raw IP storage in analytics tables.
