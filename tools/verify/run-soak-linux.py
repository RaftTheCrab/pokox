#!/usr/bin/env python3
"""OD-6 D4: Linux soak driver — the re-created run-6 driver.

The Linux counterpart of tools/verify/run-burnin.ps1 (which BURNIN.md's run-6
entry names as its Windows sibling). What it does, in order:

  1. Preflight: a 30 s single-host fleet run to fail fast on a broken build
     before committing the sandbox to a four-hour soak.
  2. The soak: one pokox_load_bots run at the RC shape (--bots 120 --hosts 6
     --tick-hz 30, reconnect cycles on). The fleet driver forks/execs the
     --host-exe processes itself and points each host's stdout at
     <out-dir>/hosts/host_<n>.log (stats lines every 2 s per
     --stats-interval-sec), so the sampler reads those logs rather than
     re-spawning hosts here.
  3. Sampler: every 30 wall-seconds, take the newest stats line from every
     host log, compute the cumulative tick-p99 from its histogram (same math
     as bot_fleet.cpp's tick_p99_from_log), and record per-process RSS and
     handle counts from /proc/<pid> (VmRSS from status, handles as open fd
     count) into burnin-samples.csv. The CSV has two row kinds:
     host=host_N.log rows carry the parsed stats line; host=proc rows carry
     rss_mb + handles for one live host pid. Host pids are the fleet's
     descendant processes matching the host executable, discovered by walking
     /proc parent chains — which also finds the real host under a wrapper
     host_exe (the heaptrack shape), where the fleet's direct child is the
     wrapper, not the host.
  4. Teardown: when the fleet exits, any host process still alive (the
     wrapper case orphans it: the fleet SIGKILLs the wrapper script, the
     traced host survives) gets SIGTERM so the host's g_stop handler shuts
     down cleanly and finalizes any attached profiler, then SIGKILL after a
     grace period. Direct host-exe runs are unaffected: the fleet stops its
     own children and this is a no-op.
  5. Gates — the script exits nonzero when any of these trip:
       - any err_* counter grows between consecutive samples
       - any sample's tick-p99 exceeds the early-run baseline
         (the max p99 seen during the first --baseline-minutes) beyond
         --tick-p99-tolerance-ms
       - a host process disappears or the fleet driver fails
"""

from __future__ import annotations

import argparse
import os
import signal
import subprocess
import sys
import time
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

# The run-6 schema (run-burnin.ps1:244) — byte-identical header, two row
# kinds per sample, so run-6 vs run-7 drift verdicts stay comparable.
CSV_HEADER = (
    "timestamp_iso,elapsed_s,host,pid,ticks,tick_p99_ms,joins,leaves,"
    "err_malformed,err_unauthenticated,err_sign_in,err_rejected,ccu,"
    "sessions,peers,rss_mb,handles"
)

ERR_COUNTERS = ("err_malformed", "err_unauthenticated", "err_sign_in", "err_rejected")


@dataclass(frozen=True)
class StatsSample:
    ticks: int
    joins: int
    leaves: int
    tick_p99_ms: int
    err_malformed: int
    err_unauthenticated: int
    err_sign_in: int
    err_rejected: int
    ccu: str
    sessions: int
    peers: int


@dataclass
class HostGateState:
    """Per-host gate tracking between samples (run-burnin.ps1's $state)."""

    prev: StatsSample | None = None
    baseline_p99: int = -1  # max p99 observed inside the baseline window


def tick_p99_from_hist(tick_ms_hist: str, ticks: int) -> int:
    """Cumulative tick-p99 from the histogram, same math as bot_fleet.cpp:
    p99 is the smallest bucket whose running count covers the top 1% (the
    C++ truncates the 1% tail count, so floor here too). "-" = empty."""
    if ticks <= 0:
        return 0
    cutoff = ticks - int(0.01 * ticks)
    seen = 0
    for bucket in tick_ms_hist.split(","):
        ms, sep, count = bucket.partition(":")
        if not sep:
            continue  # the "-" empty-histogram marker
        seen += int(count)
        if seen >= cutoff:
            return int(ms)
    return 0


def parse_stats_line(line: str) -> StatsSample | None:
    """Parse one "stats key=value ..." line into a sample, or None."""
    if not line.startswith("stats "):
        return None
    fields: dict[str, str] = {}
    for pair in line[len("stats ") :].split(" "):
        key, sep, value = pair.partition("=")
        if sep:
            fields[key] = value

    def num(name: str) -> int:
        raw = fields.get(name)
        return int(raw) if raw else 0

    return StatsSample(
        ticks=num("ticks"),
        joins=num("joins"),
        leaves=num("leaves"),
        tick_p99_ms=tick_p99_from_hist(fields.get("tick_ms_hist", "-"), num("ticks")),
        err_malformed=num("err_malformed"),
        err_unauthenticated=num("err_unauthenticated"),
        err_sign_in=num("err_sign_in"),
        err_rejected=num("err_rejected"),
        ccu=fields.get("ccu", "-"),
        sessions=num("sessions"),
        peers=num("peers"),
    )


def read_latest_stats(log_path: Path) -> StatsSample | None:
    """Newest stats line in a host log (the host emits one every 2 s)."""
    try:
        with open(log_path, "r", errors="replace") as f:
            tail = f.readlines()[-5:]
    except OSError:
        return None
    for line in reversed(tail):
        sample = parse_stats_line(line.strip())
        if sample is not None:
            return sample
    return None


def proc_cmdline(pid: int) -> list[str]:
    try:
        raw = Path(f"/proc/{pid}/cmdline").read_bytes()
    except OSError:
        return []
    return [tok.decode(errors="replace") for tok in raw.split(b"\0") if tok]


def proc_comm(pid: int) -> str:
    try:
        return Path(f"/proc/{pid}/comm").read_text(errors="replace").strip()
    except OSError:
        return ""


def proc_children_map() -> dict[int, int]:
    """pid -> ppid for every live process, from /proc/<pid>/stat (the field
    after the parenthesized comm; a comm may contain ')' or spaces)."""
    parents: dict[int, int] = {}
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            stat = (entry / "stat").read_text(errors="replace")
            ppid = int(stat[stat.rindex(")") + 1 :].split()[1])
        except (OSError, ValueError, IndexError):
            continue
        parents[int(entry.name)] = ppid
    return parents


def is_host_process(pid: int, host_names: set[str]) -> bool:
    argv0 = proc_cmdline(pid)
    if argv0 and os.path.basename(argv0[0]) in host_names:
        return True
    return proc_comm(pid) in host_names


def descendant_hosts(fleet_pid: int, host_names: set[str]) -> list[int]:
    """Live host processes under the fleet: every descendant of fleet_pid
    that looks like the host executable. Walking the whole subtree (not just
    direct children) is what finds the real host under a wrapper host_exe
    like `exec heaptrack ... pokox_host`."""
    parents = proc_children_map()
    children: dict[int, list[int]] = {}
    for pid, ppid in parents.items():
        children.setdefault(ppid, []).append(pid)
    hosts: list[int] = []
    stack = [fleet_pid]
    while stack:
        pid = stack.pop()
        for child in children.get(pid, []):
            stack.append(child)
            if child != fleet_pid and is_host_process(child, host_names):
                hosts.append(child)
    return sorted(hosts)


def proc_rss_handles(pid: int) -> tuple[float, int] | None:
    """(rss_mb, open-fd count) from /proc/<pid>; None once the pid is gone."""
    try:
        with open(f"/proc/{pid}/status", "r", errors="replace") as f:
            rss_kb = next(
                int(line.split()[1])
                for line in f
                if line.startswith("VmRSS:")
            )
        handles = len(os.listdir(f"/proc/{pid}/fd"))
    except (OSError, StopIteration, ValueError):
        return None
    return round(rss_kb / 1024, 1), handles


def teardown_hosts(seen_pids: set[int], host_names: set[str]) -> None:
    """SIGTERM any surviving host process so its g_stop shutdown finalizes
    cleanly (what an attached heaptrack needs to flush), then SIGKILL after
    a grace period. Identity-checked so a recycled pid is never signalled."""
    alive = [pid for pid in seen_pids if is_host_process(pid, host_names)]
    if not alive:
        return
    for pid in alive:
        try:
            os.kill(pid, signal.SIGTERM)
        except OSError:
            pass
    deadline = time.monotonic() + 30.0
    while time.monotonic() < deadline:
        alive = [pid for pid in alive if is_host_process(pid, host_names)]
        if not alive:
            return
        time.sleep(1.0)
    for pid in alive:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass


class Summary:
    """Run log mirrored to stdout and burnin-summary.txt."""

    def __init__(self, path: Path) -> None:
        self.path = path

    def write(self, text: str) -> None:
        print(text, flush=True)
        with open(self.path, "a") as f:
            f.write(text + "\n")


def run_fleet(fleet_exe: str, host_exe: str, fleet_args: list[str],
              out_path: Path, err_path: Path) -> subprocess.Popen[bytes]:
    out = open(out_path, "wb")
    err = open(err_path, "wb")
    return subprocess.Popen(
        [fleet_exe, host_exe, *fleet_args], stdout=out, stderr=err
    )


def preflight(fleet_exe: str, host_exe: str, tick_hz: int, log_dir: Path,
              summary: Summary) -> None:
    """30 s single-host fleet run: fail fast before the long soak."""
    summary.write("preflight: 20 bots, 1 host, 30 s steady")
    preflight_log = log_dir / "preflight"
    preflight_log.mkdir(parents=True, exist_ok=True)
    fleet = run_fleet(
        fleet_exe, host_exe,
        ["--bots", "20", "--hosts", "1", "--steady-seconds", "30",
         "--reconnects", "1", "--tick-hz", str(tick_hz), "--max-tick-p99-ms", "0",
         "--log-dir", str(preflight_log)],
        preflight_log / "fleet.out", preflight_log / "fleet.err",
    )
    try:
        fleet.wait(timeout=180)  # the preflight run itself needs ~35 s
    except subprocess.TimeoutExpired:
        fleet.kill()
        fleet.wait()
        raise RuntimeError("preflight fleet hung past 180 s; killed")
    if fleet.returncode != 0:
        raise RuntimeError(
            f"preflight fleet failed (exit {fleet.returncode}); see {preflight_log}"
        )
    pf_stats = read_latest_stats(preflight_log / "host_0.log")
    if pf_stats is None:
        raise RuntimeError("preflight produced no stats line; sampler would be blind")
    summary.write(f"preflight ok: ticks={pf_stats.ticks} tick_p99={pf_stats.tick_p99_ms}ms")


def soak(args: argparse.Namespace, host_names: set[str], summary: Summary) -> int:
    """The main sampling loop. Returns the driver's exit code."""
    out_dir = args.out_dir
    host_log_dir = out_dir / "hosts"
    csv_path = out_dir / "burnin-samples.csv"

    fleet_args = [
        "--bots", str(args.bots), "--hosts", str(args.hosts),
        "--steady-seconds", str(args.steady_seconds), "--reconnects", str(args.reconnects),
        "--tick-hz", str(args.tick_hz), "--slots-per-host", str(args.slots_per_host),
        "--max-tick-p99-ms", "0",  # 0 = pure recording; the gates below own the verdict
        "--log-dir", str(host_log_dir),
    ]
    summary.write(f"fleet args: {Path(args.fleet_exe).name} {Path(args.host_exe).name} {' '.join(fleet_args)}")

    with open(csv_path, "w") as f:
        f.write(CSV_HEADER + "\n")

    fleet = run_fleet(args.fleet_exe, args.host_exe, fleet_args,
                      out_dir / "fleet.out", out_dir / "fleet.err")
    summary.write(f"fleet pid={fleet.pid} start={datetime.now(timezone.utc).isoformat()}")

    started = time.monotonic()
    baseline_sec = args.baseline_minutes * 60
    next_sample = started + args.sample_seconds
    # Per-host tracking state, keyed by log name.
    state = {f"host_{h}.log": HostGateState() for h in range(args.hosts)}
    gate_tripped: str | None = None
    seen_host_pids: set[int] = set()

    try:
        while fleet.poll() is None:
            now = time.monotonic()
            if now < next_sample:
                time.sleep(min(1.0, next_sample - now))
                continue
            next_sample += args.sample_seconds
            elapsed = int(now - started)
            live_pids = descendant_hosts(fleet.pid, host_names)
            seen_host_pids.update(live_pids)

            for name, host_state in state.items():
                stats = read_latest_stats(host_log_dir / name)
                if stats is None:
                    continue  # no stats line yet (first seconds)

                # err-growth gate: counters are cumulative, so any increase trips.
                if host_state.prev is not None:
                    prev = host_state.prev
                    for counter in ERR_COUNTERS:
                        current = getattr(stats, counter)
                        if current > getattr(prev, counter) and gate_tripped is None:
                            gate_tripped = (
                                f"err growth: {name} {counter} "
                                f"{getattr(prev, counter)} -> {current} at {elapsed}s"
                            )

                # tick-p99 baseline gate: baseline = max p99 over the early window.
                if elapsed <= baseline_sec:
                    if stats.tick_p99_ms > host_state.baseline_p99:
                        host_state.baseline_p99 = stats.tick_p99_ms
                elif (stats.tick_p99_ms > host_state.baseline_p99 + args.tick_p99_tolerance_ms
                      and gate_tripped is None):
                    gate_tripped = (
                        f"tick-p99 regression: {name} p99={stats.tick_p99_ms}ms > "
                        f"baseline {host_state.baseline_p99}ms "
                        f"(+{args.tick_p99_tolerance_ms} tol) at {elapsed}s"
                    )

                host_state.prev = stats
                timestamp = datetime.now(timezone.utc).isoformat()
                row = ",".join([
                    timestamp, str(elapsed), name, "",
                    str(stats.ticks), str(stats.tick_p99_ms),
                    str(stats.joins), str(stats.leaves),
                    str(stats.err_malformed), str(stats.err_unauthenticated),
                    str(stats.err_sign_in), str(stats.err_rejected),
                    stats.ccu, str(stats.sessions), str(stats.peers),
                    "", "",
                ])
                with open(csv_path, "a") as f:
                    f.write(row + "\n")

            # RSS + handle rows for the live host processes (pid-keyed rows).
            # The stats columns stay empty; rss_mb + handles are the payload.
            for pid in live_pids:
                rss_handles = proc_rss_handles(pid)
                if rss_handles is None:
                    continue
                rss_mb, handles = rss_handles
                timestamp = datetime.now(timezone.utc).isoformat()
                row = ",".join([
                    timestamp, str(elapsed), "proc", str(pid),
                    *[""] * 11,  # ticks..peers: stats rows own those columns
                    str(rss_mb), str(handles),
                ])
                with open(csv_path, "a") as f:
                    f.write(row + "\n")

            if len(live_pids) < args.hosts and elapsed > 60 and gate_tripped is None:
                gate_tripped = (
                    f"host processes: expected {args.hosts}, found {len(live_pids)} at {elapsed}s"
                )

            if gate_tripped is not None:
                break
    finally:
        # Never leave the fleet or an orphaned host behind on the sandbox.
        if fleet.poll() is None:
            fleet.terminate()
            try:
                fleet.wait(timeout=10)
            except subprocess.TimeoutExpired:
                fleet.kill()
                fleet.wait()
        teardown_hosts(seen_host_pids, host_names)

    fleet_exit = fleet.wait()
    summary.write(f"fleet end={datetime.now(timezone.utc).isoformat()} exit={fleet_exit}")

    # --- verdict ---------------------------------------------------------
    try:
        fleet_out = (out_dir / "fleet.out").read_text(errors="replace")
    except OSError:
        fleet_out = ""
    fleet_ok = "LOAD_BOTS_OK" in fleet_out
    duration = int(time.monotonic() - started)

    summary.write(f"duration_s={duration}")
    if gate_tripped is not None:
        summary.write(f"GATE_FAIL: {gate_tripped}")
        rc = 1
    elif fleet_exit != 0 or not fleet_ok:
        summary.write(f"FLEET_FAIL: exit={fleet_exit} LOAD_BOTS_OK={fleet_ok}")
        rc = 1
    else:
        summary.write(f"SOAK_OK duration_s={duration} csv={csv_path}")
        rc = 0
    return rc


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--fleet-exe", required=True, help="path to pokox_load_bots")
    parser.add_argument("--host-exe", required=True,
                        help="path to pokox_host (or a wrapper around it, e.g. heaptrack)")
    parser.add_argument("--out-dir", default="",
                        help="default: artifacts/burnin-sandbox-<timestamp>")
    parser.add_argument("--bots", type=int, default=120)
    parser.add_argument("--hosts", type=int, default=6)
    parser.add_argument("--steady-seconds", type=int, default=14400)
    parser.add_argument("--reconnects", type=int, default=2000)
    parser.add_argument("--tick-hz", type=int, default=30)
    parser.add_argument("--slots-per-host", type=int, default=1)
    parser.add_argument("--baseline-minutes", type=int, default=30,
                        help="early-run window that fixes the p99 baseline")
    parser.add_argument("--tick-p99-tolerance-ms", type=int, default=0,
                        help="extra ms a late sample may exceed the baseline by")
    parser.add_argument("--sample-seconds", type=int, default=30)
    parser.add_argument("--skip-preflight", action="store_true")
    args = parser.parse_args()

    host_exe = str(Path(args.host_exe).resolve())
    # A wrapper host_exe (heaptrack shape) traces the real host under a
    # different name, so the plain binary name is always a candidate too.
    # Script suffixes name the wrapper, not the host, and are dropped.
    host_names = {os.path.basename(host_exe), Path(host_exe).stem, "pokox_host"}
    host_names = {n for n in host_names if not n.endswith((".sh", ".py"))}

    for exe in (args.fleet_exe, args.host_exe):
        if not os.path.exists(exe):
            parser.error(f"missing binary: {exe}")

    out_dir = (Path(args.out_dir) if args.out_dir
               else Path("artifacts") / f"burnin-sandbox-{datetime.now().strftime('%Y%m%d-%H%M%S')}")
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "hosts").mkdir(exist_ok=True)
    args.out_dir = out_dir

    summary = Summary(out_dir / "burnin-summary.txt")
    commit = subprocess.run(["git", "rev-parse", "HEAD"], capture_output=True, text=True)
    summary.write(f"soak start={datetime.now(timezone.utc).isoformat()} "
                  f"commit={commit.stdout.strip() if commit.returncode == 0 else '?'}")

    if not args.skip_preflight:
        preflight(args.fleet_exe, host_exe, args.tick_hz, out_dir / "hosts", summary)

    # SIGTERM of the driver itself must still tear the fleet and any orphaned
    # host down, so soak()'s finally block runs.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    return soak(args, host_names, summary)


if __name__ == "__main__":
    sys.exit(main())
