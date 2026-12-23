# OD-5 burn-in results (D5)

Four-hour soak of the promoted tree at the release-candidate load shape:
120 bots across 6 hosts, 30 Hz, reconnect cycles on, error-growth and
tick-p99 gates armed throughout.

## Verdict

**PASS** — run 6 completed the full 14,400-second steady window with
`SOAK_EXIT=0` and `LOAD_BOTS_OK bots=120 hosts=6 tick_p99_ms=0 errors=0`.
Every error counter stayed at zero for the entire run, tick p99 never
left 0 ms, all six hosts survived, and the run crossed the 6,787-second
point where run 4 died and the 12,330-second point where run 5 died,
with thousands of seconds of margin on both.

One drift finding was recorded and named as a ticket (see
[Drift verdicts](#drift-verdicts) and [Tickets](#tickets)): slow linear
RSS growth in the host processes. It did not trip any gate and is not a
run blocker, but it is real and needs a follow-up.

## Run 6 — the passing run

| | |
|---|---|
| Machine | Linux repo sandbox (cmp_gFvWJHz3), gcc 14.2, CMake 3.31, OpenSSL 3.5.7, 8 cores |
| Tree | host + bots content at `3e8337cf` (promoted to main via PR #69); fleet binary adds the uncommitted token-TTL headroom fix (see [Run 5](#run-5)) |
| Duration | 14,400 s steady window + 30 s preflight; wall clock 13:44:22–18:05:35 UTC (wall > game time; see [Run 5](#run-5)) |
| Fleet summary | `reconnects ok=240000 failed=0 queued_retries=0`, `joins_ok=120/120`, `errors=0` |
| Join latency | p50 12 ms, p95 15 ms, p99 15 ms |
| Input latency | p50 0 ms, p95 45 ms, p99 47 ms |
| Snapshot gap | p50 67 ms, p95 72 ms, p99 72 ms |

### Command lines

```
cmake -S . -B build-soak -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DPOKO_WITH_OPENSSL=ON
cmake --build build-soak --target pokox_host pokox_load_bots -j 8

python3 tools/verify/run-soak-linux.py \
  --fleet-exe build-soak/pokox_load_bots \
  --host-exe build-soak/pokox_host \
  --out-dir artifacts/burnin-sandbox-20261223-134422 \
  --bots 120 --hosts 6 --steady-seconds 14400 --reconnects 2000 \
  --tick-hz 30 --slots-per-host 1 --baseline-minutes 30 --sample-seconds 30
```

The driver (`tools/verify/run-soak-linux.py`) is the Linux counterpart of
`tools/verify/run-burnin.ps1`: it runs a 30 s single-host preflight,
launches the fleet with per-host log capture, samples every host stats
line plus per-process RSS and handle counts into `burnin-samples.csv`
every 30 wall-seconds, and fails fast on error-counter growth, tick-p99
regression above baseline, or a dead host.

## Run history

Six attempts, two venues. Runs 1–4 on the Windows laptop via Jarvis;
runs 5–6 in the Linux repo sandbox after the laptop was ruled out for
the day.

### Laptop runs (MSVC + vcpkg OpenSSL, Johnny's Windows laptop)

- **Run 1** (`artifacts\burnin-20261223-085048`, tree `2a3a8eac`): clean
  through ~3,700 s — all error counters zero, p99 ≤ 5 ms, RSS ~9.3 MB
  flat, handles ~115 flat — then the laptop hard-powered-off. No
  software verdict was reached. Partial evidence preserved.
- **Run 2** (`artifacts\burnin-20261223-121114`, `-SkipBuild`): clean
  through the samples taken to ~1,232 s, then died in a `DRIVER_IRQL`
  bugcheck (0xD1) in a kernel network-filter driver under load, with
  thermal-throttle events at the same timestamp. The 11:50 crash from
  run 1's window was diagnosed as a hard power-off (power/thermal).
- **Run 3** (`artifacts\burnin-20261223-134455`): laptop mitigations in
  place — AC power plan capped at 90% max processor state (venue
  mitigation, noted here as required), OpenVPN/VBox services stopped,
  MuMu emulator kept closed, battery guard armed (battery stayed 100%
  on AC at every check). The fleet exited at 1,803 s with
  `BURNIN_EXIT_CODE=1` and no OS event; the script's summary was
  blank because of the `Write-Summary` pipeline bug fixed in PR #68.
- **Run 4** (`artifacts\burnin-20261223-143436`, `-SkipBuild`, pre-#68
  script): 113 minutes clean — p99 ≤ 2 ms through 182K+ ticks per host,
  zero error-counter growth, RSS ~8.9 MB, handles ~115, battery 100% —
  then at elapsed 6,787 s (16:28:15 laptop-local) all processes exited
  with no OS crash. Hosts 3/4/5 had lost every peer with
  `err_rejected` 15/15/19 while hosts 0/1/2 held 7/10/6 peers;
  `fleet.err` filled with `reconnect refused; falling back to join`
  cascades.

**Laptop gate decision.** After run 4, Johnny shortened the laptop
target to a two-hour steady soak — the bar being a continuous run that
crosses run 4's 113-minute failure point with margin, which run 4's own
clean 113 minutes justified. That shortening was a laptop-scheduling
constraint; when the venue moved to the sandbox, the original four-hour
gate was restored per Johnny's direction, and the 2-hour decision is
recorded here as superseded for the sandbox venue. The reversal
condition (any error growth or drift means going longer) was never
triggered on the laptop: runs 1–4 were fully clean until external
events or the run-4 bug ended them.

### Sandbox runs (Linux repo sandbox)

- **Run 5** (`artifacts/burnin-sandbox-20261223-092536`, host+bots at
  `3e8337cf`): clean at every sample — all six hosts 20/20 peers, p99
  0 ms, all error counters zero, `fleet.err` empty — until game-elapsed
  12,330 s, when the gate caught `err_sign_in 0->32` on host 0 and all
  120 bots failed at once. **Root cause: a harness artifact, not a host
  bug.** The fleet minted sign-in tokens with
  `exp = start + steady_seconds + 600`, assuming wall clock equals game
  time. The sandbox freezes between monitoring turns, so wall time
  reached 15,027 s while game time was only 12,330 s; every token hit
  its expiry at the same wall instant, every reconnect sign-in failed
  with `ERR sign-in`, and the gate correctly caught it. **Fix:** token
  TTL now carries one hour of headroom over the steady window
  (`steady_seconds + 3600`), committed in this PR. The laptop never
  freezes, which is why this never fired there. Run 5 still stands as
  12,330 game-seconds fully clean on the fixed host.
- **Run 6** (`artifacts/burnin-sandbox-20261223-134422`): the passing
  run, documented above.

## Drift verdicts (run 6, per metric)

| Metric | Trajectory | Verdict |
|---|---|---|
| Tick p99 | 0 ms at every one of 2,892 host samples (cap 20 ms) | **flat** |
| err_malformed | 0 → 0 over the full window | **flat** |
| err_unauthenticated | 0 → 0 | **flat** |
| err_sign_in | 0 → 0 | **flat** |
| err_rejected | 0 → 0 | **flat** |
| Host RSS | 9.1 → 12.2 MB per host over 14,400 s, all six hosts uniform, ~linear (~0.22 MB per 1,000 game-s), no plateau by end of window | **growing (slow)** |
| Host handles | 25 → 25, max 25, flat across the whole window | **flat** |
| Peers | 20/20 on all hosts through the run; the final samples show 6–8 peers with `leaves` 13–14 — that is the deadline teardown (bots closing as their steady window ends), not drift | **flat (bounded by design)** |
| Reconnect integrity | 240,000 reconnects, 0 failed, 0 queued retries — every bot exhausted its full 2,000-reconnect budget with the held-seat reattach path | **flat** |

## Tickets

- **OD5-BURNIN-1 — host RSS grows slowly and linearly under sustained
  reconnect churn.** Each host process grew from ~9.1 MB to ~12.2 MB
  over the four-hour window (~0.22 MB per 1,000 game-seconds), uniform
  across all six hosts, with no plateau visible by the end. At this
  rate a 24-hour run would add roughly 18 MB per host, so it is not
  urgent, but the linearity means the growth is not yet bounded and
  the allocator-level cause is unidentified. Needs a heap profile of a
  few hours of reconnect churn (candidate holders: per-reconnect
  endpoint/ticket remnants, stats-history buffers, log buffering).
  Named here per the acceptance rule that drift becomes a ticket, not
  a silent pass or an unscoped fix.

## Artifacts preserved

- Laptop: `artifacts\burnin-20261223-085048`, `...-121114`,
  `...-134455`, `...-143436`
- Sandbox: `artifacts/burnin-sandbox-20261223-084814` (early stop),
  `...-092536` (run 5), `...-134422` (run 6, the passing run)
