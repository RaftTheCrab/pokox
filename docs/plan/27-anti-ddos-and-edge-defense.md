# 27 — Anti-DDoS, Flood Defense & Edge Protection Spec

**Goal:** Keep `pokox_host`, `backend/workers/`, and the Web Portal online under volumetric L3/L4 floods, L7 HTTP/WebSocket floods, and application-layer griefing—without blocking legitimate players or amplifying attacks.

---

## 1. L3 / L4 Network & UDP/TCP Flood Defense

### 1.1 Edge Scrubbing & Firewalling (`backend/infra/`)
- **Control Plane & Web:** Sit behind Anycast CDN/WAF (Cloudflare) with origin IPs firewalled so **only** Cloudflare/edge IPs can reach HTTP/S ports (`80`/`443`). Direct-to-origin HTTP is blocked at the VPS firewall (`ufw` / `iptables` / security groups).
- **Game Plane (`pokox_host`):**
  - Run behind Edgegap / Anycast UDP/TCP proxy where possible, or enforce strict kernel/socket limits on VPS:
  - Enable `net.ipv4.tcp_syncookies = 1` (SYN flood protection).
  - Restrict UDP `7777` and WS `7778` ingress; drop fragmented/oversized UDP packets (`len > net::kMaxDatagramBytes`) immediately.

### 1.2 Zero-Amplification & Pre-Auth Drop Rules (`server/host/`)
- **No unauthenticated amplification:** `pokox_host::handle_datagram()` **must never** send a response larger than the incoming datagram to an unauthenticated peer, and invalid/unauthenticated binary game frames get **silence** (`{}`), never an error packet.
- **Zero state allocation on garbage:** Drop malformed headers, oversized packets, or unknown peers *before* inserting into `peers_` or `sessions_`.

---

## 2. L7 HTTP & WebSocket Flood Defense (`workers/edge`, `workers/ratelimit`, `ws_host.hpp`)

### 2.1 WebSocket Hardening (`pokox_host` / `ws_host.hpp`)
- **Handshake deadline:** Close TCP connections that do not complete the RFC 6455 HTTP Upgrade within `5 seconds` (Slowloris defense).
- **Connection caps:** Hard cap `kMaxTcpConnections` and `kMaxPeersPerIp` (e.g., `8` concurrent sockets per IP, `512` total per `pokox_host` instance).
- **Frame caps:** Reject unmasked client frames (`F-07`), cap single WS frame payload (`<= 64 KB`), and disconnect peers sending invalid opcodes or sustained `> 60` `INPUT` frames/sec.

### 2.2 Sliding-Window Rate Limits (`storage/valkey/ratelimit/`)
- **Tiered limits (fail-closed `429 Retry-After`):**
  - `POST /auth/signin`: `10 req/min` per IP, `30 req/hr` per device.
  - `POST /match/allocate`, `/match/reconnect`: `20 req/min` per `user_id`, `60 req/min` per IP.
  - `POST /economy/*`: `30 req/min` per `user_id`.
  - `POST /publish/*`, `/support/*`: `5 req/hr` per `user_id` / API key.
- **Graceful load shedding:** When backend Postgres/Valkey latency exceeds `p95 > 250 ms`, shed non-critical read endpoints (`/status` cached, `/news` cached) with `503` while preserving active `reconnect` and `heartbeat` traffic.

---

## 3. Botnets, Credential Stuffing & Queue Griefing

- **Bot challenge:** Trigger Cloudflare Turnstile / Proof-of-Work challenge at `workers/edge` when an IP/ASN triggers `> 5` failed `SIGNIN`s or anomalous `JOIN` bursts.
- **Queue deduplication:** One `user_id` can hold at most **1** active `MatchQueue` ticket (`queued_peer_` deduplication); spamming `JOIN` with new `request_id`s replaces or rejects rather than growing the queue.
- **Automated temporary bans:** Peers exceeding `100` invalid HMAC/unmasked frames/min are added to a time-boxed (`15 min`) Valkey/firewall blocklist.

---

## 4. Anti-DDoS Verification Tests (`backend/tests/load/`, `backend/tests/chaos/`)

1. **Slowloris & Half-Open Socket Test:** Open `500` idle TCP sockets to `pokox_host --ws-port`; verify legitimate client still connects and plays within `< 100 ms`, and idle sockets are reaped at `5 s`.
2. **UDP / WS Garbage Flood Test:** Blast `10,000` random/unmasked/forged-HMAC packets/sec at `pokox_host`; verify `0` crashes under ASan, `0` amplification replies, and `working_set_mb` stays flat.
3. **Valkey Rate-Limit Burst Test:** Send `50 req/s` to `/auth` and `/match/allocate`; verify `429` triggers deterministically and clears after window expiry.
