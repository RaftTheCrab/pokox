# 07 — V1.0 Infrastructure, Live Ops & Security (`G18`)

This spec covers **V1-07** through **V1-09**: hardening the server, delivery pipeline, moderation, and completing `PENT-01`–`07`.

## 1. Production VPS & TLS (`wss://`) (`V1-07`)

- **TLS Termination:** Place Caddy (or Nginx) in front of `pokox_host --ws-port 7778`:
  - Public clients connect over `wss://play.poko.example/ws` -> proxied to `127.0.0.1:7778`.
  - Update `SessionClient` (`client/windows/net/control/`) to support TLS/Schannels or a TLS wrapper when `wss://` is configured.
- **Authentication:**
  - Replace dev-mode trust-any-UID `SIGNIN <uid>` with real Firebase ID token JWT verification at the Worker/Host boundary (`server/identity/`).
  - Enforce key rotation (`old/idn-08-key-rotation-drill.md`) and kill-switch (`old/idn-07-kill-switch-test.md`) in production config.
- **Operations:**
  - `systemd` unit for `pokox_host` with `POKO_TICKET_SECRET` loaded from `/etc/poko/host.env` (`chmod 0600`), automatic restart, and structured logging.

## 2. Live Patcher, Publishing & Moderation (`V1-08`)

- **Auto-Updater (`G8`):**
  - Wire `pokox.exe` startup to `client/windows/update/manifest` + `client/windows/core/patcher` + `poko_publishing_github_release` / `delta_patch`.
  - Verify 1,000-point chunk resume (`G8`) against a real HTTP/GitHub Release endpoint.
- **Publish Pipeline & Moderation (`G12`, `G13`, `MOD-05`):**
  - Implement `MOD-05` (remaining moderation workflow/appeal hook) and connect `poko_publishing_publish_gate` (`G12`) + `poko_publishing_release_registry` (`G13`, 2-moderator approval + immutable audit log).

## 3. Formal Security Pass (`PENT-01`–`PENT-07` → Gate `G18`) (`V1-09`)

| ID | Target | Verification Method |
|---|---|---|
| **PENT-01** | Auth, tickets, session hijack | Live exploit script against `pokox_host`: replay spent nonces, forge HMAC, steal another user's `session_id`, expired tickets |
| **PENT-02** | Network parser fuzzing | Mutated/truncated/oversized WebSocket frames (`F-07` unmasked, invalid opcodes), malformed CBOR, and fuzzed UDP datagrams under ASan |
| **PENT-03** | Mute VM sandbox | Malicious `.mute` scripts: infinite loops (budget trap), deep recursion (`max_call_depth`), integer overflow, denied hostcall capabilities |
| **PENT-04** | Economy & Exchange | Concurrent duplicate `idem_key` bursts, negative/overflow amounts, offline Pokoin grant attempts (`G9`), 100-trader conservation (`G14`) |
| **PENT-05** | Publish & Asset supply chain | Path traversal in `.pkx`/`.pmes` keys, oversized KTX2/PMES headers, tampered manifest signatures (`PUB-03`) |
| **PENT-06** | Bot & DoS rate limits | Connection flood, `SIGNIN`/`JOIN` spam, queue exhaustion against `pokox_host` |
| **PENT-07** | Production readiness | Secret rotation drill (`idn-08`), emergency kill-switch (`idn-07`), backup/restore, and monitoring alerts |
