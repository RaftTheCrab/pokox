# 24 — Backend Control Plane, Edge Workers & API Gateway Spec

**Distinction:**
- **Game Server (`server/host/` → `pokox_host`):** Stateful 30 Hz real-time simulation, `PkbAuthority`, `HostRuleRunner`, and UDP/WS game frames.
- **Backend (`backend/workers/`):** Stateless HTTP/Edge control plane that handles authentication, matchmaking allocation, ticket minting, economy APIs, publishing, moderation, rate limiting, and routing—*never* running 30 Hz game ticks.

---

## 1. Edge & Routing Layer (`workers/edge`, `workers/proxy`, `workers/routing`, `workers/ratelimit`)

- **Entry point:** All client/web HTTPS requests enter through `workers/edge` + `workers/ratelimit` (backed by `storage/valkey/ratelimit`).
- **Rate limits (fail-closed `429 Retry-After`):**
  - `POST /auth/*`: `10 req/min` per IP, `30 req/hr` per device.
  - `POST /match/allocate`, `/match/reconnect`: `20 req/min` per user.
  - `POST /economy/*`: `30 req/min` per user, strict `Idempotency-Key` header required.
  - `POST /publish/*`: `5 req/hr` per developer key (`Device` trust required).
- **Security headers:** Strict CSP, HSTS, `nosniff`, `X-Frame-Options: DENY` (`15-security-threat-model-and-tests.md`).

## 2. Core Worker Services (`backend/workers/`)

### 2.1 Auth & Trust Worker (`workers/auth/`)
- Verifies Firebase ID token JWTs (`aud`, `iss`, `exp`, revocation list in Valkey/Postgres).
- Enforces `age_gate.py` and `step_up` trust checks (`G5`) before minting short-lived session tokens.

### 2.2 Matchmaker & Slot Control Worker (`workers/match/`, `workers/control/`)
- **Endpoints:**
  - `POST /match/allocate` → ranks `Ready` slots (`score = w_rtt*rtt + w_load*ccu - affinity`), enforces `kPlatformCcuCap = 20` (`G11`), wakes `Cold` slots via `jobs/wake`, or queues in `MatchQueue`. Returns a `30 s` `TicketSigner` HMAC ticket (`session_id`, `slot_id`, `nonce`, `version`, `mac`) + target `wss://slot-<id>.poko.example/ws`.
  - `POST /match/reconnect` → validates `session_id` + single-use `nonce` (`F-08` `salt`), checks `30 s` window, issues fresh ticket (`G4`).
  - `POST /dev/slot/heartbeat` → internal slot-to-backend heartbeat (authenticated with mTLS/HMAC internal key); refreshes TTL without trusting slot-reported player counts (`slot_registry.hpp`).

### 2.3 Economy Worker (`workers/economy/`)
- Executes `economy_legal_gate.py` + ACID Postgres `SERIALIZABLE` ledger transactions (`server/economy/`).
- Rejects duplicate `Idempotency-Key` replays and enforces `G9` (no offline minting) & `G10` (`SUM(delta) == 0`).

### 2.4 Publishing & Moderation Workers (`workers/publishing/`, `workers/moderation/`)
- **`publishing/`:** Runs `legal_preflight.py`, `dmca_agent.py`, `takedown_gate.py`, and Ed25519 manifest checks (`G12`), writing verified bundles to `storage/r2` and word pointers to `storage/d1` + `storage/postgres`.
- **`moderation/`:** Runs `moderation_gate.py`, enforces 2-moderator approval (`G13`), and serves replay clips from `storage/r2`.

### 2.5 Cache, Telemetry & Cron (`workers/cache/`, `workers/telemetry/`, `workers/cron/`)
- `cache/`: Edge-caches read-only `/catalog`, `/status`, and `PUB-07` version manifests (`TTL 30 s`).
- `telemetry/`: Runs `telemetry_gate.py` (strips PII before forwarding to `observability/logs` & `metrics`).
- `cron/`: Triggers `backend/jobs/` schedules.
