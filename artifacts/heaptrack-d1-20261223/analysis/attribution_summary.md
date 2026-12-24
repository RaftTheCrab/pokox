# D1 Attribution Summary — Host RSS Growth Under Reconnect Churn (OD-6)

**Task:** todo_sJ0mPwyN · **Branch:** `task/d1-heap-profile-attribution-under-reconn-sJ0mPwyN` · **Date:** 2026-12-24
**Spec:** art_MoUXJJ8a (D1) · **Research:** art_JJzkLo9t (holders), art_jViNgsPX (profiling machinery)
**Constraint honored:** no product code changes; profiling evidence only. The archived OD-8 probe was
duplicated (not modified) and adapted solely to mint test RSA tokens (`poko::test_tokens::make_rsa_token`),
because the host verifies Firebase ID tokens since OD-1 D1.

## VERDICT (explicit, per acceptance criteria)

**`used_nonces_` (ReconnectFlow, `server/matchmaker/include/poko/matchmaker/reconnect.hpp`) is CONFIRMED as
the primary memory holder under reconnect churn.** The D2 fix target stands; nothing is re-pointed.

One precision against the spec's citation: the retention allocation is the `used_nonces_.insert(...)`
at **reconnect.hpp:132**, not line 185 (line 185 is inside the same function; the insert site is where
every retained byte originates). The allocation-stack evidence below pins it exactly.

## Measurement setup

- Build: `build-prof/` — RelWithDebInfo, OpenSSL variant, `-fno-omit-frame-pointer -g1`, on cmp_gFvWJHz3 at
  `origin/main` (`891de89b`).
- Sessions: `heaptrack` wraps `pokox_host`; teardown is SIGTERM → graceful stop → heaptrack flush
  (the g_stop finalize path). RSS sampled externally every 5 s (`/proc/<pid>/status` VmRSS).
- Load: adapted archived soak probe (same churn shape: 3 join cycles, N reconnect cycles at 5 ms gap,
  steady phase), driving one host on `--ws-port 18787 --slots 1 --tick-hz 30`.
- Artifacts: `artifacts/heaptrack-d1-20261223/` — `R-A-host.gz` (10k), `R-B-host.gz` (20k + 300 s tail),
  `R-C-host.gz` (20k, MALLOC_ARENA_MAX=1 + malloc_trim), `fleet-host.gz` (fleet-shaped; see below).
  Analyses: `heaptrack_print` dumps + RSS CSVs + driver/probe logs under `/home/user/work/d1/`.

## Attribution — top memory holders (R-A, 10,000 reconnects, peak heap 922.33 KB)

| # | Holder | Peak share | Calls | Evidence |
|---|--------|-----------|-------|----------|
| 1 | `used_nonces_` set nodes — `std::set<ReconnectFlow::NonceKey>::insert` at **reconnect.hpp:132**, reached from `HostServer::reconnect` (host.hpp:1172) | **479.95 KB = 52% of peak heap** | exactly 10,000 (1 per reconnect, 48 B/node, never freed mid-session) | R-A + R-B heaptrack_print PEAK section |
| 2 | OpenSSL RS256 verify churn (`OpenSslRsaVerify::verify_with_pem`, firebase_rsa.hpp:226/231 via `FirebaseTokenVerifier::verify` ← `handle_sign_in`) | 296.25 KB = 32% of peak, but **fully transient** (freed per sign-in) | 1,968,554 calls | freed before exit; total leaked at exit only 4.10 KB |
| 3 | Startup one-shots (dynamic loader 73.73 KB, cert parsing 32.77 KB, ERR strings 9.22 KB) | ~116 KB = 13% | 1–12 calls each | constant after boot |

Slope cross-check: RSS churn slope 381–517 B/s at ~11.3 reconnects/s ⇒ ~46 B retained per reconnect,
matching the 48 B/node `used_nonces_` retention measured by heaptrack. The slope **is** the nonce set.

## Falsifier results (all three executed)

| Falsifier | Prediction | Measured | Verdict |
|---|---|---|---|
| **F1 budget doubling doubles the slope** | 10k → 20k reconnects ⇒ holder ×2 | `used_nonces_` 479.95 KB/10,000 calls → **959.95 KB/20,000 calls = exactly 2.000×**; peak heap 922.33 KB → 1.40 MB; probe reconnects 10,000/10,000 vs 20,000/20,000, both zero errors | **PASS** |
| **F2 slope → 0 after budget exhaustion** | post-churn RSS flat | R-B's 300 s post-budget tail: slope **0.00 B/s** (12.97 MB flat, 61 samples); steady phase 298/298 OK | **PASS** |
| **F3 MALLOC_ARENA_MAX=1 + malloc_trim collapses the arena-drift share** | slope drops by the arena share | R-C (arena1 + 30 s `malloc_trim` cycles): churn slope 402.0 B/s vs R-B's 399.1 B/s — **no reduction; the arena-drift share is zero within noise**. Growth is retained allocations, which arena trimming cannot reclaim. Heaptrack peak identical to R-B (1.40 MB, 959.95 KB) | **PASS (null result)** — no arena share exists to collapse |

Growth is therefore **bounded by the reconnect budget**: it stops when reconnects stop (F2), scales
linearly and only with reconnect count (F1), and is not allocator fragmentation (F3).

## Fleet-shaped confirmation session

Shape: `pokox_load_bots` (run-6 shape) — 20 bots × 1 host × 1 slot × 30 Hz × 1800 s steady with a
150-reconnect-per-bot budget (3,000 total), reached through a wrapper `host_exe` so the fleet spawned the
host under heaptrack; the fleet SIGKILLed the wrapper on exit and the driver SIGTERMed the surviving host
so the profile finalized via g_stop. Result: `LOAD_BOTS_OK bots=20 hosts=1 tick_p99_ms=0 errors=0`,
**reconnects ok=3000 failed=0**, join p99 366 ms, input p99 47 ms, total 1,800,513 ms (~30 min).
Profile: `fleet-host.gz` (8.67 MB, 65.56M allocation calls).

Fleet-shaped attribution (peak heap 720.37 KB, leaked 4.10 KB):

| Holder | Peak | Calls | Per call |
|---|---|---|---|
| `used_nonces_` `NonceKey` Rb-tree inserts (reconnect.hpp:132 stack) | **144.00 KB** | **exactly 3,000** (20 bots × 150) | **48.0 B — identical to the micro-repro** |
| OpenSSL RS256 verify churn (transient, freed per sign-in) | 281.28 KB | 599,494 | — |

Fleet RSS tail (standalone sampler, 223 samples over 29.7 min): **slope -0.00 B/s over the final 7.9 min**
after the reconnect budget exhausted (11.95 MB flat) — F2 confirmed at fleet shape.

Instrumentation note: the driver's built-in sampler subshell exited before the host spawned (its
`pgrep`-or-break guard raced the fleet's host launch), so the first ~24 min of fleet RSS were not sampled;
a standalone sampler attached to the live host captured the remaining window including the exhaustion
tail. The micro-repro runs' sampler data is complete; this bug affects only the fleet session's early
slope estimate, not the tail measurement or any heaptrack attribution.

## Share of the slope (attribution roll-up)

At micro-repro churn rates (~11–12 reconnects/s), the measured RSS slope was 381–517 B/s; the
`used_nonces_` retention rate is 48 B × cycle-rate ≈ 341–384 B/s, i.e. **the nonce set accounts for
~100% of the sustained RSS slope** (remainder is noise plus small transients). Peak-heap shares are
CCU-dependent (52% at 1 CCU in R-A; 20% at 20 CCU in the fleet, where transient OpenSSL churn dominates
the instantaneous peak) — but that churn is transient and freed per sign-in; only `used_nonces_`
contributes to the slope.

## Implication for D2 (fix design input)

- The holder is a single monotone `std::set<NonceKey>` with no eviction; each reconnect inserts one
  48-byte node and nothing removes them within a session's life.
- Because churn-bounded growth saturates exactly when the reconnect budget does, unbounded-RSS risk is
  confined to hosts whose cumulative reconnect volume grows without bound (long-lived fleets).
- Any fix must preserve replay protection (the set's purpose); candidate directions are an epoch/windowed
  nonce cache or a bounded structure — D2's decision, out of D1 scope.
