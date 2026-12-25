# Load-test harness (P6 D2)

Three CI-runnable tools fill this directory. The plan targets they gate:
**p99 tick < 20 ms at 20 CCU/slot at 30 Hz** and **≥100 concurrent loopback
sessions** (full-replan.md:102, plan 26 §3).

| Tool | What it runs | Where it runs |
|---|---|---|
| `bot_fleet.cpp` → `pokox_load_bots` | N concurrent `SessionClient`s against real `pokox_host` processes: sign in → join → steady INPUT/SNAP play → abrupt disconnect + RECONNECT cycles → leave. Reports join/input latency and snapshot-staleness percentiles, and the tick p99 parsed from the host's D1 stats histogram. | ctest `pokox_load_soak` (the per-PR 60 s soak, OpenSSL builds); `--hosts P` for the multi-process loopback RC run |
| `control_plane_profile.test.ts` | In-process control plane + concurrent synthetic callers over `/v1/catalog`, `/v1/matchmake`, `/v1/tickets/store`, `/v1/tickets/exchange` (and `/v1/exchange/*` with Postgres). Reports p50/p95/p99 per route and asserts tier behavior under flood (match 20/min, default 120/min, Retry-After present). | `pr.yml` node-portal job (Postgres legs active); hermetic without `POKOX_PG_URI` |
| `exchange_burst.test.ts` | 100 concurrent traders through the real gate chain (auth → tier → preflightTrade → SERIALIZABLE order tx): 100 lists, 50 fills, 25 cancels. Ledger conservation is asserted **during** the burst (a monitor samples per-tx sums every 250 ms), not only after. | `pr.yml` node-portal job; self-skips without `POKOX_PG_URI` |

## The per-PR soak (CI)

Registered as ctest `pokox_load_soak` in OpenSSL builds; the `linux-openssl`
CI job runs it with the rest of the suite:

```
pokox_load_bots <pokox_host>            # defaults: 20 bots, 60 s, 1 host, 30 Hz
```

The driver spawns the host itself (ephemeral WS port, generated ticket secret,
the repo's published test keypair for sign-ins), plays the fleet, parses the
host log's `stats tick_ms_hist=` lines, and exits nonzero on any error or when
the tick-p99 gate (`--max-tick-p99-ms`, default 20) trips.

## The ≥100-session loopback run (per RC, re-runnable on demand)

Not a per-PR gate (locked budget). One command:

```
pokox_load_bots <pokox_host> --bots 120 --hosts 6 --steady-seconds 60 --log-dir /tmp/loopback-rc
```

Six host processes, 20 sessions each (the 20-players-per-slot cap), bots
distributed round-robin. Results land in `RESULTS.md`.

## Notes

- The harness reads D1's observability: the host's periodic
  `stats tick_ms_hist=...` line is the tick-p99 source — no new listener.
- SNaps are drained inside `SessionClient::send_input`/`poll`; staleness is
  measured as the gap between successive `last_snap()` changes.
- The two node tests use `--test-force-exit` in CI: a failed assertion can
  strand an in-flight SERIALIZABLE transaction, which would wedge
  `pool.end()` (and the job) forever.
- Measured results and the bottleneck log: `RESULTS.md`.
