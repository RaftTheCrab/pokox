# D2 measured results

Every number below is from a run executed while authoring D2 (2026-12-21,
Debian 13 container, GCC 14 / Node 24, loopback). The environment is shared
CPU, so treat absolute latencies as comparative; the CI-per-PR soak re-runs
the headline rows on every PR. Re-run commands are in `README.md`.

## Plan-target status

| Target | Result |
|---|---|
| p99 tick < 20 ms at 20 CCU/slot at 30 Hz | **0 ms bucket** (every tick sub-millisecond) in the 60 s soak and the loopback run |
| ≥100 concurrent loopback sessions | **120 sessions** (6 host processes × 20), 60 s steady, 0 errors |

## 60 s single-host soak — before/after the fan-out fix

20 bots, 1 slot, 30 Hz, 2 reconnect cycles per bot (40 total), fresh host
process per run. "Before" = `pokox_host` built from the release-base commit
`2cfbec91` (the per-frame linear scan in `WsHost::deliver`); "after" = the
connection-indexed fan-out this PR ships.

| Metric | Before (linear scan) | After (indexed) |
|---|---|---|
| joins ok | 20/20 | 20/20 |
| reconnects ok | 40/40 | 40/40 |
| errors | 0 | 0 |
| tick p99 (host histogram) | 0 ms bucket | 0 ms bucket |
| join_ms p50 / p95 / p99 | 12 / 15 / 15 | 11 / 15 / 15 |
| input_ms p50 / p95 / p99 | 1 / 46 / 47 | 1 / 46 / 47 |
| snap_gap_ms p50 / p95 / p99 | 67 / 72 / 72 | 67 / 72 / 72 |

**Honest reading:** at the V1 target (20 CCU/slot, 30 Hz) the fan-out is not
the binding constraint — every tick, before and after, lands in the
sub-millisecond histogram bucket. The fix is structural headroom, not a
measured wall-clock win at this scale: it replaces the O(clients × frames)
per-tick scan (400 string comparisons/tick at 20 CCU, quadrupling per CCU
doubling) with one hash lookup per frame, so the term that would have bound
above 20 CCU is gone. What the harness *did* discriminate — with numbers — is
below: the first version of the indexed fan-out had a stale-index bug that
routed frames to the wrong socket, and the fleet caught it as hundreds of
client-side HMAC mismatches (269–284 errors per run, all `hmac mismatch` on
framed SNaps) within a 10 s run. The harness watches that error counter on
every PR.

## ≥100-session loopback multi-process run (RC evidence)

`pokox_load_bots <host> --bots 120 --hosts 6 --steady-seconds 60`:

- 120/120 joins, 240/240 reconnects, **0 errors**, 63 s wall.
- tick p99 = 0 ms bucket on **all six** host processes; the D1 stats lines
  confirm `ccu=1:20 sessions=1` per host (full 20 CCU/slot) with
  `err_*` counters zero.
- join_ms p50 / p95 / p99 = 12 / 15 / 16 (the join phase is deliberately
  staggered 25 ms per bot, so `joins_per_sec=1` reflects the stagger, not a
  bottleneck).
- input_ms p50 / p95 / p99 = 1 / 46 / 47; snap_gap_ms p50 / p95 / p99 =
  67 / 72 / 72 (client sampling cadence; ~2 ticks per observed change).

Re-runnable on demand; not a per-PR gate (locked budget).

## Control-plane HTTP profile

Hermetic on SQLite (Node 24), 20 concurrent identities × 4 rounds, plus the
flood tiers on a second isolated server instance:

| Route | n | p50 | p95 | p99 | status mix |
|---|---|---|---|---|---|
| catalog (public) | 80 | 17 ms | 104 ms | 120 ms | 200×80 |
| matchmake (firebase) | 80 | 17 ms | 68 ms | 114 ms | 503×80 (`no_ready_slot` — the honest tail without a host; still includes the dead-slot UPDATE + slot scan) |
| tickets/store (service) | 20 | 16 ms | 22 ms | 22 ms | 201×20 |
| tickets/exchange (firebase) | 40 | 18 ms | 38 ms | 58 ms | 200×20, 410×20 (single-use replay) |

Flood tier behavior — exact, on the isolated instance:

- match tier (20/min): first **20** admitted (503 no_ready_slot), **5** × 429,
  `Retry-After` present on every refusal.
- default tier (120/min): first **120** catalog reads admitted, **10** × 429.

With Postgres: exchange list p50/p95 = 37/54 ms, fill p50/p95 = 44/95 ms
(6 sellers + 6 buyers, seller/buyer split so no account both sells and buys —
a mutual fill chain is exactly the alternating pattern the wash-trade detector
freezes, which the first draft hit and the harness surfaced as 409s).

## Exchange burst (100 concurrent traders, Postgres)

100 traders through the real gate chain (firebase auth → economy tier →
preflightTrade's four sequential round trips → SERIALIZABLE order tx), served
by the routes' own production pool posture (`max: 2`):

- 100 lists + 50 fills + 25 cancels in **1.0 s** (179 ops/s), **0 × 5xx**.
- list p50/p95/p99 = 275 / 374 / 432 ms; fill 153 / 301 / 317 ms;
  cancel 55 / 117 / 118 ms — queued behind the max:2 pool by design.
- **Conservation during load:** the 250 ms monitor found zero per-tx
  imbalances and a zero whole-ledger sum at every sample while trades were in
  flight; post-burst reconciliation (per-tx sums, total, balances cache) is
  clean.

## D2 exchange-path before/after (OD-5 D2, 2026-12-22)

Same machine, same shape as the burst above (Debian 13 container, Postgres
17.12, Node 22.14, loopback), 100 traders through the real gate chain. The
D2 changes: `preflightTrade`'s four sequential pool checkouts collapse to two
(account resolution, then age tier + device trust + daily velocity in one
query — every gate keeps its exact predicate and refusal reason), and the
exchange pool's `max` reads `POKOX_PG_POOL_MAX` (default **2** — byte-for-byte
today's posture when unset; the moderation and portal pools are untouched).

Five interleaved runs per posture to cancel shared-CPU drift; medians:

| Posture | list p50/p95/p99 (ms) | fill p50/p95/p99 (ms) | cancel p50/p95/p99 (ms) | ops/s | 5xx |
|---|---|---|---|---|---|
| before: 4 preflight round trips, `max: 2` | 368 / 471 / 482 | 264 / 497 / 513 | 50 / 115 / 127 | 122 | 0 |
| after: 2 preflight round trips, `max: 2` (default, env unset) | 341 / 439 / 488 | 246 / 461 / 527 | 51 / 87 / 121 | 135 | 0 |
| after: 2 preflight round trips, `POKOX_PG_POOL_MAX=8` | 338 / 442 / 473 | 272 / 498 / 587 | 52 / 126 / 130 | 128 | 0 |

**Honest reading:** the collapse buys +11% median ops/s and ~7% off list/fill
p50, 0 × 5xx throughout, conservation clean. The tails barely move because the
burst is bound by the SERIALIZABLE order transactions (connection hold plus
the 40001 retry backoff), not by the preflight checkouts — that is exactly why
the round-trip cut is a real but partial win. Widening the pool to 8 moves
nothing at this 100-trader scale (128 vs 135 ops/s is inside run noise): the
env var is deployment posture for larger deployments, not a lever this
microbenchmark discriminates.

## Bottlenecks surfaced — and what was done

Nothing below is silently shelved.

1. **WsHost::deliver O(n²) fan-out** — **fixed** (connection-indexed);
   before/after numbers above. The harness also caught the first version's
   stale-index bug (269–284 hmac-mismatch errors in a 10 s run) — fixed in the
   same commit.
2. **SERIALIZABLE order transactions collide under concurrent bursts**
   (`40001` → every collision surfaced to the player as 409 `ledger_rejected`;
   the profile's 12-way burst refused listings at a 3-retry budget) —
   **fixed**: `pgExchangeSql`'s `transaction` now retries 40001 up to 5
   attempts with jittered backoff. Safe by construction: the per-row UNIQUE
   `idem_key` turns an already-posted row into a no-op, so a retry can never
   double-post; exhaustion still surfaces as the honest refusal. The burst
   above (0 × 5xx, clean conservation) runs against the retry.
3. **Matchmake writes SQLite on every call** (the dead-slot UPDATE) —
   **fixed on this release branch by D1** (the deferred sweep: a join no
   longer writes on the hot path; numbers recorded with D1's PR). The
   measurement below is the pre-D1 posture, kept for the before/after trail:
   measured in the profile (the 503 path still pays it). It was the designed
   posture for V1 single-process scale; a Valkey-backed slot store stays
   ticketed (P6 spec scope boundary).
4. **Exchange preflight = 4 sequential Postgres round trips per mutation
   through a max:2 pool** — **fixed (D2), with numbers above**: the preflight
   collapses to 2 checkouts (+11% median ops/s, list p50 368→341 ms, fill
   p50 264→246 ms), and the pool max reads `POKOX_PG_POOL_MAX` so sizing is a
   deployment decision in code at last. At the 100-trader burst scale the
   widened pool is flat (measured, above) — the order transactions bind first.

## CI job minutes (for the D7 cost doc)

Local measurements (shared-CPU container): the 60 s soak runs 61 s wall after
build; the profile ~1 s; the burst ~2 s. In CI the soak rides the existing
`linux-openssl` job (adds the one target's build time + ~1 run-minute), and
the two node tests ride the `node-portal` job (adds well under a run-minute
plus `npm ci`). The measured CI minutes from the first runs on this PR are
recorded into D7's coverage doc.
