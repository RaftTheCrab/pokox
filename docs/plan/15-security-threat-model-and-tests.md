# 15 — Security Threat Model, Required Controls & Test Matrix

This document specifies **what security controls must be built into every component** and **every type of security test** required before V1.0 (and V2.0) launch.

---

## 1. Per-Component Security Controls ("What Must Go Into Every Thing")

### 1.1 Network & Transport (`pokox_host`, `ws_host.hpp`, `SessionClient`, TLS Proxy)
- **Transport encryption:** Production traffic uses `wss://` (TLS 1.3 via Caddy/Nginx) or DTLS/AEAD (`crypto_aead.hpp`) for UDP game frames. Plain `ws://` is permitted only on `127.0.0.1` / LAN dev.
- **RFC 6455 framing:** Refuse unmasked client frames (`F-07`), cap frame payload size, reject fragmented control frames and invalid opcodes.
- **Per-frame authentication & replay protection:**
  - Every game frame carries a 16-byte truncated HMAC-SHA256 (`frame.hpp`) keyed per-client via `derive_frame_key(ticket.mac, session_id, client_id, nonce)`.
  - 32-bit sliding replay window (`ack_bits_of` / `seen_seqs`) drops duplicate or out-of-window sequence numbers (`G4`).
- **Rate limiting & DoS caps:**
  - Cap max concurrent connections, max pending `MatchQueue` entries, max `INPUT` rate per peer (e.g., 60 Hz), and max text verb line length (`handle_text`).
  - Malformed or unauthenticated frames get generic `ERR` or silence—never stack traces, internal IDs, or secret material.

### 1.2 Identity, Tickets & Sessions (`server/identity/`, `server/matchmaker/`)
- **Ticket signing (`TicketSigner`):**
  - 30-second expiry derived strictly from MAC-covered `issued_tick` (never client-carried `expires_tick`).
  - Domain-separated HMAC-SHA256 nonces (`POKONONC`) mixed with monotonic `salt` / `nonce_seq` (`F-08`) so same-second reconnects never collide or reuse spent credentials.
- **Single-use nonces (`ReconnectFlow`):**
  - Nonce is burned on first valid presentation (even if window/slot check fails), preventing replay.
  - `RECONNECT` binds `session_id` + `nonce` + authenticated `user_id` + `client_id`.
- **Production auth (`V1-07`):**
  - Verify Firebase ID token JWT signature, `aud`, `iss`, `exp`, and revocation status (`revocation_gate_test.cpp`) before issuing `SIGNIN`.
  - Step-up auth (`step_up_test.cpp`) required for `Device` trust (`G5`), trading, publishing, and moderation.

### 1.3 Binary Parsers & Asset Loaders (`engine/foundation/`, `engine/resource/`, `engine/scene/`)
- **Untrusted input rule:** Every `.pkx` (CBOR), `.pmes` (PokoMesh), `.ktx2`, `.ui.json`, and `.pkb` file is treated as adversarial:
  - Validate magic bytes, version numbers, and header checksums first.
  - Bounds-check every offset/length before slicing; reject integer overflows (`size * stride > remaining_bytes`).
  - Enforce hard allocation caps (max vertex count, max texture dimensions, max CBOR nesting depth, max entity count) before `std::vector::resize`.
  - Reject path traversal (`..`, absolute paths, NUL bytes) in asset/mesh keys (`PENT-05`).

### 1.4 Mute Language & VM Sandbox (`mute/`)
- **Deterministic execution budget:** Every `run_register_module` call enforces `max_instructions` (`kTickBudget = 100'000`) and `max_call_depth` (`64`), trapping cleanly on exhaustion.
- **Capability gating:** Scripts cannot invoke privileged hostcalls unless both the module's `@requires` mask and the host's granted `capabilities` allow it (`capability_test.cpp`).
- **No raw pointers or unbounded allocations:** Scripts only access host-owned `WorldHostContext` / `CameraHostContext` via generation-checked integer handles (`decode_entity_handle`).
- **Strict FP determinism:** `poko_fp_strict_flags` (`/fp:strict` / `-fno-fast-math -ffp-contract=off -frounding-math`) + MXCSR trap masking.

### 1.5 Economy & Publishing (`server/economy/`, `server/publishing/`, `server/moderation/`)
- **Conservation & idempotency:** Every Pokoin transfer uses a double-entry ledger summing to `0` (`G10`) and a unique `idem_key` (`idempotency.cpp`). Negative/overflow amounts fail closed.
- **Offline isolation:** Offline play grants `0` Pokoins (`G9`).
- **Signed releases & 2-mod audit:** Published packages require Ed25519 manifest signature verification (`signing_test.cpp`), preflight capability checks (`PUB-03`, `G12`), and 2-moderator approval (`G13`) for takedowns.

### 1.6 Website & Web Portal (`16-website-and-web-portal.md`)
- **HTTP Security Headers:**
  - `Content-Security-Policy` (strict `script-src 'self'`, `object-src 'none'`, `frame-ancestors 'none'`).
  - `Strict-Transport-Security: max-age=31536000; includeSubDomains; preload`.
  - `X-Content-Type-Options: nosniff`, `Referrer-Policy: strict-origin-when-cross-origin`.
- **Auth & API:** `HttpOnly; Secure; SameSite=Lax` cookies (or short-lived Bearer JWTs), CSRF tokens on state-changing routes, strict CORS allowlist, parameterized SQL queries (zero string-interpolated SQL), and per-IP/per-account rate limiting.

---

## 2. All Security Test Types Required

| Test Type | What It Catches | Tools / Harness in Repo | Gate |
|---|---|---|---|
| **Negative Unit Tests** | Off-by-one bounds, expired tickets, wrong policy (`ServerOwned` spoofing) | CTest (`session_test`, `allocator_test`, `reconnect_test`, `capability_test`) | `G3`–`G5`, `G12` |
| **AddressSanitizer (ASan)** | Buffer overflows, use-after-free, stack/heap corruption | `build-verify-asan-509b2feb` (`/fsanitize=address`) | `PENT-02` |
| **UBSan / Strict Compiler** | Signed overflow, unaligned access, implicit narrowing | `/W4 /WX /sdl /analyze` (`build-wx2`) + Linux GCC/Clang `-fsanitize=undefined` | `PENT-02` |
| **Rust Safety & Clippy** | Unsafe pointer misuse, panics across C ABI (`SHL-08` `-3`) | `cargo clippy --all-targets -- -D warnings`, `shell_panic_test`, `shell_reentrancy_test` | `SHL-08`, `SHL-13` |
| **Mutation & Fuzzing** | Malformed CBOR, truncated WS/UDP frames, corrupted bytecode | `bytecode_vm_test` (3,000-mutation loop), `live_session_probe` (bad frames), libFuzzer/cargo-fuzz on parsers | `PENT-02`, `PENT-03` |
| **Red-Team & Replay Drills** | Nonce reuse, session hijack, forged HMAC, unmasked WS frames | `pokox_red_team_suite`, `soak_probe`, `idn-07` kill-switch, `idn-08` key rotation | `PENT-01`, `G18` |
| **Concurrency & Burst Stress** | Race conditions on 20-CCU cap, duplicate `idem_key` double-spend | `pokox_economy_trade_trust_test` (100 traders), `pokox_economy_ledger_conservation_test` | `G10`, `G11`, `G14` |
| **Web / API Security Scan** | XSS, CSRF, open redirects, missing CSP/HSTS, broken auth | Automated OWASP ZAP / Playwright auth-boundary tests against staging portal | `WEB-06`, `G18` |
