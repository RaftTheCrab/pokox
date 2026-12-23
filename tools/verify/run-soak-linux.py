#!/usr/bin/env python3
"""OD-5 D5 Linux soak driver — port of tools/verify/run-burnin.ps1 (sandbox track).

Same gates as the PowerShell script: any err_* growth between consecutive
samples, any tick-p99 above the early-run baseline (first BaselineMinutes)
plus tolerance, a host process disappearing, or the fleet exiting early is a
nonzero exit. RSS/handle columns come from /proc instead of the Windows
process object; everything else is the same CSV shape.
"""
import csv, math, os, re, shutil, subprocess, sys, time
from datetime import datetime, timezone

STATS_RE = re.compile(
    r"stats tick_ms_hist=(\S+) ticks=(\d+) joins=(\d+) leaves=(\d+) "
    r"err_malformed=(\d+) err_unauthenticated=(\d+) err_sign_in=(\d+) err_rejected=(\d+) "
    r"ccu=(\S+) sessions=(\d+) peers=(\d+)")

def tick_p99(hist_token):
    """Smallest bucket whose cumulative count covers total - floor(0.01*total)."""
    counts = []
    for tok in hist_token.split(","):
        b, _, n = tok.partition(":")
        counts.append((int(b), int(n)))
    total = sum(n for _, n in counts)
    if total == 0:
        return 0
    cutoff = total - int(0.01 * total)
    seen = 0
    for bucket, n in sorted(counts):
        seen += n
        if seen >= cutoff:
            return bucket
    return counts[-1][0]

def summary(msg):
    line = f"[{datetime.now(timezone.utc).isoformat()}] {msg}"
    print(line, flush=True)

def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--fleet-exe", required=True)   # pokox_load_bots; spawns hosts itself
    ap.add_argument("--host-exe", required=True)    # pokox_host; the fleet's first argument
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--bots", type=int, default=120)
    ap.add_argument("--hosts", type=int, default=6)
    ap.add_argument("--steady-seconds", type=int, default=14400)
    ap.add_argument("--tick-hz", type=int, default=30)
    ap.add_argument("--reconnects", type=int, default=2000)
    ap.add_argument("--slots-per-host", type=int, default=1)
    ap.add_argument("--sample-seconds", type=int, default=30)
    ap.add_argument("--baseline-minutes", type=int, default=30)
    ap.add_argument("--tick-p99-tolerance-ms", type=int, default=0)
    ap.add_argument("--skip-preflight", action="store_true")
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    log_dir = os.path.join(args.out_dir, "hosts")
    os.makedirs(log_dir, exist_ok=True)
    csv_path = os.path.join(args.out_dir, "burnin-samples.csv")
    fleet_out = os.path.join(args.out_dir, "fleet.out")
    fleet_err = os.path.join(args.out_dir, "fleet.err")

    if not args.skip_preflight:
        summary("preflight: 30 s single-host fleet run")
        pre = subprocess.run(
            [args.fleet_exe, args.host_exe, "--bots", "20", "--hosts", "1",
             "--steady-seconds", "30", "--tick-hz", str(args.tick_hz), "--reconnects", "2",
             "--slots-per-host", "1", "--max-tick-p99-ms", "0",
             "--log-dir", os.path.join(args.out_dir, "preflight")],
            capture_output=True, text=True, timeout=180)
        if pre.returncode != 0:
            summary(f"PREFLIGHT_FAIL: exit={pre.returncode}")
            sys.stderr.write(pre.stderr[-2000:])
            return 1
        summary("preflight ok")

    steady_seconds = args.steady_seconds
    with open(csv_path, "w", newline="") as f:
        csv.writer(f).writerow(
            ["timestamp_iso", "elapsed_s", "host", "pid", "ticks", "tick_p99_ms", "joins",
             "leaves", "err_malformed", "err_unauthenticated", "err_sign_in", "err_rejected",
             "ccu", "sessions", "peers", "rss_mb", "handles"])

    fleet_args = [
        args.fleet_exe, args.host_exe,
        "--bots", str(args.bots), "--hosts", str(args.hosts),
        "--steady-seconds", str(steady_seconds), "--reconnects", str(args.reconnects),
        "--tick-hz", str(args.tick_hz), "--slots-per-host", str(args.slots_per_host),
        "--max-tick-p99-ms", "0",  # recording only; the gates below own the verdict
        "--log-dir", log_dir]
    summary(f"fleet args: {' '.join(fleet_args)}")
    out_f, err_f = open(fleet_out, "w"), open(fleet_err, "w")
    fleet = subprocess.Popen(fleet_args, stdout=out_f, stderr=err_f)
    summary(f"fleet pid={fleet.pid} start={datetime.now(timezone.utc).isoformat()}")

    baseline = {}       # host -> max p99 seen in the baseline window
    prev_errs = {}      # host -> (malformed, unauthenticated, sign_in, rejected)
    baseline_end = time.monotonic() + args.baseline_minutes * 60
    startup_grace = time.monotonic() + 90  # hosts emit stats every 2 s; wait them out
    t0 = time.monotonic()
    fail = None

    def host_pids():
        pids = []
        for p in os.listdir("/proc"):
            if p.isdigit():
                try:
                    with open(f"/proc/{p}/comm") as fh:
                        if fh.read().strip() == "pokox_host":
                            pids.append(int(p))
                except OSError:
                    pass
        return sorted(pids)

    def stop_all():
        # fleet first, then any strayed hosts; SIGTERM then SIGKILL.
        for sig in (2, 9):
            try:
                fleet.send_signal(sig)
            except ProcessLookupError:
                pass
            for pid in host_pids():
                try:
                    os.kill(pid, sig)
                except ProcessLookupError:
                    pass
            time.sleep(2)

    try:
        while True:
            now = time.monotonic()
            elapsed = int(now - t0)
            if now - t0 >= steady_seconds + 90:  # fleet does joins + summary after steady
                break
            ts = datetime.now(timezone.utc).isoformat()
            rows = []
            for h in range(args.hosts):
                log = os.path.join(log_dir, f"host_{h}.log")
                stats = None
                if os.path.exists(log):
                    with open(log, "rb") as fh:
                        fh.seek(max(0, os.path.getsize(log) - 65536))
                        for line in fh.read().decode(errors="replace").splitlines():
                            if line.startswith("stats tick_ms_hist="):
                                stats = line
                if stats is None:
                    if now < startup_grace:
                        continue  # host still booting; sample lands on a later pass
                    fail = fail or f"host {h}: no stats line yet (log missing or silent)"
                    break
                m = STATS_RE.match(stats)
                if not m:
                    fail = fail or f"host {h}: unparseable stats line: {stats[:120]}"
                    break
                hist = m.group(1)
                p99 = tick_p99(hist)
                errs = tuple(int(m.group(i)) for i in range(5, 9))
                if h in prev_errs and any(b > a for a, b in zip(prev_errs[h], errs)):
                    grew = [f"{name}={a}->{b}" for name, a, b in
                            zip(("err_malformed", "err_unauthenticated", "err_sign_in", "err_rejected"),
                                prev_errs[h], errs) if b > a]
                    fail = fail or f"host {h}: err growth at elapsed {elapsed}: {', '.join(grew)}"
                prev_errs[h] = errs
                if now < baseline_end:
                    baseline[h] = max(baseline.get(h, -1), p99)
                elif p99 > baseline.get(h, 0) + args.tick_p99_tolerance_ms:
                    fail = fail or (f"host {h}: tick p99 {p99} ms exceeds baseline "
                                    f"{baseline.get(h)}+{args.tick_p99_tolerance_ms} ms at elapsed {elapsed}")
                rows.append([ts, elapsed, f"host_{h}.log", "", m.group(2), p99,
                            m.group(3), m.group(4), m.group(5), m.group(6), m.group(7),
                            m.group(8), m.group(9), m.group(10), m.group(11), "", ""])
            if fail:
                break
            # fleet early-exit check: a normal exit happens only after the
            # steady window (plus join/summary time); anything sooner is a fail
            if fleet.poll() is not None and elapsed < steady_seconds:
                rc = fleet.returncode
                tail = ""
                try:
                    tail = open(fleet_err).read()[-500:]
                except OSError:
                    pass
                fail = (f"fleet exited early rc={rc} at elapsed {elapsed}; stderr tail: {tail!r}")
                break
            for pid in host_pids():
                try:
                    rss_kb = 0
                    for line in open(f"/proc/{pid}/status"):
                        if line.startswith("VmRSS:"):
                            rss_kb = int(line.split()[1])
                    handles = len(os.listdir(f"/proc/{pid}/fd"))
                    rows.append([ts, elapsed, "proc", pid] + [""] * 11 + [round(rss_kb / 1024, 1), handles])
                except OSError:
                    fail = fail or f"host pid {pid} disappeared at elapsed {elapsed}"
            if fail:
                break
            with open(csv_path, "a", newline="") as f:
                csv.writer(f).writerows(rows)
            time.sleep(args.sample_seconds - (time.monotonic() - now) % args.sample_seconds)
    except KeyboardInterrupt:
        summary("interrupted; preserving partial data")
        stop_all()
        return 1

    # Fleet may still be finishing its summary; give it a grace window.
    try:
        fleet_rc = fleet.wait(timeout=180)
    except subprocess.TimeoutExpired:
        summary("fleet did not exit within the grace window; stopping it")
        stop_all()
        fleet_rc = -1

    if fail is None:
        summary(f"BURNIN_OK steady_seconds={steady_seconds}")
        return 0
    summary(f"GATE_FAIL: {fail}")
    stop_all()
    return 1

if __name__ == "__main__":
    sys.exit(main())
