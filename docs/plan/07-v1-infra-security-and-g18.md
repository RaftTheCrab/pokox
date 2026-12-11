# 07 — V1.0 Infrastructure, Live Ops & Security (`G18`)

## 1. Public Server & TLS (`wss://`)

Currently `pokox_host` listens on plain `ws://` (`--ws-port 7778`) and UDP (`--port 7777`).
- Put a **TLS reverse proxy** (Caddy or Nginx with Let's Encrypt) in front of `pokox_host --ws-port` for public `wss://` connections.
- Update `SessionClient` / client launcher to support `wss://` (or TLS-terminated endpoints) and verify reconnection over TLS.
- Configure `systemd` service, log rotation, crash restarts, and `--secret` loaded from environment (`$POKO_TICKET_SECRET`) with `0600` permissions.

## 2. Live Delivery, Economy & Moderation (`G8`, `G12`, `G13`, `MOD-05`)

- Stand up the GitHub Releases / object-store mirror (`PUB-01`–`PUB-09`) so `pokox.exe` auto-updates via chunked delta patching (`G8`).
- Enable real Firebase Auth token verification on the Worker/Matchmaker boundary (replacing test-only `SIGNIN <uid>` trust in production).
- Complete `MOD-05` and verify two-moderator approval + immutable audit logs (`G13`) in the live ops flow.

## 3. Formal Security Pass (`PENT-01`–`PENT-07` → Gate `G18`)

`pokox_red_team_suite` covers baseline automated checks, but **G18** requires formal verification and evidence for all 7 `PENT` rows:
- **PENT-01:** Auth / ticket / session hijack & replay tests against live `pokox_host`.
- **PENT-02:** Network fuzzing (malformed WebSocket frames, oversized CBOR, truncated UDP datagrams) under AddressSanitizer.
- **PENT-03:** Mute VM sandbox escape / infinite loop / memory exhaustion / hostcall capability bypass audit.
- **PENT-04:** Economy duplication, negative-amount, idempotency race, and exchange manipulation audit.
- **PENT-05:** Publish pipeline tampering (forged manifest signature, path traversal in `.pkx` / `.pmes`).
- **PENT-06:** Bot / rate-limit / anti-automation checks on `SIGNIN`, `JOIN`, and economy faucets.
- **PENT-07:** Production readiness checklist (secrets rotation `idn-08`, kill-switch `idn-07`, monitoring/alerts).
