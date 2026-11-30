#!/usr/bin/env python3
"""Evaluation set for the agent team protocol.

Each case is a scenario a real team hits, run against a throwaway checkout so it
never touches live state. This is the bar a change to bus.py/roster.py must
clear before the team relies on it: coordination that silently loses a claim,
lets an implementer sign their own work, or keeps a dead seat's lock forever is
worse than no bus at all.

    python tools/agentsync/eval_team.py [-v]

Prints one line per case, then the score. Exit 0 only when every case passes.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import uuid
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent

SEATS = {
    "poko-engine": "engine",
    "poko-mute": "mute",
    "poko-net": "net",
    "poko-identity": "identity",
    "poko-assets": "assets",
    "poko-client": "client",
    "poko-economy": "economy",
    "poko-ops": "ops",
    "poko-tester": "tester",
    "poko-verifier": "verifier",
    "poko-reviewer": "reviewer",
}

QUEUE_ROW = (
    "- **MUT-50:** hostcall versioning.\n"
    "- **MUT-51:** emitter determinism.\n"
    "- **ENG-40:** vulkan clear.\n"
)


class Sandbox:
    def __init__(self) -> None:
        # Not tempfile.mkdtemp: in this sandbox a directory it creates refuses
        # nested writes, and every case builds a small checkout inside.
        base = Path(os.environ.get("POKO_EVAL_ROOT") or tempfile.gettempdir())
        self.root = base / f"poko-eval-{uuid.uuid4().hex[:8]}"
        try:
            self.root.mkdir(parents=True)
        except OSError:
            self.root = Path.cwd() / ".tmp-build" / f"agentsync-eval-{uuid.uuid4().hex[:8]}"
            self.root.mkdir(parents=True)
        (self.root / "tools/agentsync").mkdir(parents=True)
        (self.root / "docs/plan").mkdir(parents=True)
        for name in ("bus.py", "roster.py"):
            shutil.copy(HERE / name, self.root / "tools/agentsync" / name)
        (self.root / "docs/plan/02-work-queue.md").write_text("# queue\n" + QUEUE_ROW, encoding="utf-8")
        for relative in ("mute/hostcall.hpp", "mute/emitter.cpp", "engine/rhi/vk.cpp"):
            target = self.root / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text("// fixture\n", encoding="utf-8")
        self.env = dict(os.environ)
        self.env["POKO_ROOT"] = str(self.root)
        self.env["POKO_HOME"] = str(self.root / "home")

    def run(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, "tools/agentsync/bus.py", *args],
            cwd=self.root,
            env=self.env,
            capture_output=True,
            text=True,
            timeout=120,
        )

    def json(self, *args: str) -> subprocess.CompletedProcess:
        return self.run(*args)


def case(fn):
    fn.is_case = True
    return fn


def join_all(box: Sandbox) -> None:
    for seat, role in SEATS.items():
        box.run("join", "--me", seat, "--role", role, "--quiet")


def queue_tasks(box: Sandbox) -> None:
    box.run(
        "task", "add", "--me", "poko-tester", "--id", "MUT-50", "--what", "hostcall versioning",
        "--files", "mute/hostcall.hpp", "--accept", "ctest -R mute_hostcall_unit", "--gated",
    )
    box.run(
        "task", "add", "--me", "poko-tester", "--id", "MUT-51", "--what", "emitter determinism",
        "--files", "mute/emitter.cpp", "--accept", "ctest -R mute_emit_unit", "--dep", "MUT-50",
        "--gated",
    )
    box.run(
        "task", "add", "--me", "poko-tester", "--id", "ENG-40", "--what", "vulkan clear",
        "--files", "engine/rhi/vk.cpp", "--accept", "ctest -R eng_clear", "--gated",
    )


@case
def join_prints_actionable_card(box: Sandbox) -> str:
    result = box.run("join", "--me", "poko-mute", "--role", "mute")
    for phrase in ("You are poko-mute", "Your lanes: MUT", "bus.py next --me poko-mute"):
        if phrase not in result.stdout:
            return f"card missing {phrase!r}"
    return ""


@case
def eleven_seats_are_live(box: Sandbox) -> str:
    join_all(box)
    out = box.run("who").stdout
    live = [line for line in out.splitlines() if " live " in line]
    if len(live) != 11:
        return f"{len(live)} seats live, expected 11"
    if len(list((box.root / ".agent-sync/registry").glob("*.json"))) != 11:
        return "registry does not hold 11 seats"
    out = box.run("roles").stdout + box.run("team").stdout
    if "poko-agent" in out or "antigravity-agent" in out:
        return "the retired seats are still on the board"
    return ""


@case
def claim_is_atomic_under_a_race(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    # Three seats that own MUT and five that do not: the lane refusals must not
    # let two lane owners both win.
    for index in (2, 3):
        box.run("join", "--me", f"poko-mute-{index}", "--role", "mute", "--quiet")
    contenders = ["poko-mute", "poko-mute-2", "poko-mute-3"] + [
        seat for seat in SEATS if seat != "poko-mute"
    ][:5]
    with ThreadPoolExecutor(max_workers=8) as pool:
        results = list(
            pool.map(
                lambda seat: box.run(
                    "claim", "--me", seat, "--id", "MUT-50", "--files", "mute/hostcall.hpp"
                ).returncode,
                contenders[:8],
            )
        )
    if results.count(0) != 1:
        return f"{results.count(0)} seats won one task, expected 1"
    return ""


@case
def lanes_are_enforced(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    result = box.run("claim", "--me", "poko-mute", "--id", "ENG-40", "--files", "engine/rhi/vk.cpp")
    if result.returncode != 5:
        return f"cross-lane claim exited {result.returncode}, expected 5"
    return ""


@case
def dependencies_block_readiness(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    out = box.run("next", "--me", "poko-mute").stdout
    if "MUT-50" not in out:
        return f"next did not offer the ready task: {out.strip()[:80]!r}"
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    out = box.run("next", "--me", "poko-mute").stdout
    if "MUT-51" in out:
        return "offered a task whose dependency is not done"
    return ""


@case
def submit_requires_ownership(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    result = box.run(
        "submit", "--me", "poko-net", "--id", "MUT-50", "--ran", "ctest", "--exit", "0"
    )
    if result.returncode != 2:
        return f"foreign submit exited {result.returncode}, expected 2"
    return ""


@case
def verify_needs_evidence(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    result = box.run("verify", "--me", "poko-verifier", "--id", "MUT-50", "--ran", "ctest")
    if result.returncode != 4:
        return f"verify without evidence exited {result.returncode}, expected 4"
    return ""


@case
def implementer_cannot_sign_own_work(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    box.run(
        "submit", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest -R mute_hostcall_unit",
        "--exit", "0", "--commit", "abc1234",
    )
    result = box.run(
        "verify", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest -R mute_hostcall_unit"
    )
    if result.returncode != 4:
        return f"self-verify exited {result.returncode}, expected 4"
    return ""


@case
def failing_acceptance_is_refused(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    box.run("submit", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest", "--exit", "0")
    result = box.run(
        "verify", "--me", "poko-verifier", "--id", "MUT-50", "--ran", "ctest", "--exit", "1"
    )
    if result.returncode != 2:
        return f"failing verify exited {result.returncode}, expected 2"
    if (box.root / ".agent-sync/done/MUT-50").exists():
        return "a failed run still closed the task"
    return ""


@case
def signed_verdict_passes_audit(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    box.run(
        "submit", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest -R mute_hostcall_unit",
        "--exit", "0", "--commit", "abc1234",
    )
    verify = box.run(
        "verify", "--me", "poko-verifier", "--id", "MUT-50", "--ran", "ctest -R mute_hostcall_unit",
        "--exit", "0",
    )
    if verify.returncode != 0:
        return f"verify failed: {verify.stderr.strip()[:90]}"
    attestation = json.loads(
        (box.root / ".agent-sync/evidence/MUT-50/attestation.json").read_text(encoding="utf-8")
    )
    if attestation.get("sig_alg") != "ed25519" or not attestation.get("sig"):
        return f"attestation not signed: {attestation.get('sig_alg')}"
    audit = box.run("audit")
    if audit.returncode != 0 or "1/1" not in audit.stdout:
        return f"audit did not pass: {audit.stdout.strip()[:90]}"
    return ""


@case
def tampered_verdict_fails_audit(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    box.run("submit", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest", "--exit", "0")
    box.run("verify", "--me", "poko-verifier", "--id", "MUT-50", "--ran", "ctest", "--exit", "0")
    path = box.root / ".agent-sync/evidence/MUT-50/attestation.json"
    payload = json.loads(path.read_text(encoding="utf-8"))
    payload["implementer"] = "poko-net"
    path.write_text(json.dumps(payload, indent=2, sort_keys=True), encoding="utf-8")
    audit = box.run("audit")
    if audit.returncode == 0:
        return "audit accepted an altered attestation"
    if "signature does not match" not in audit.stdout:
        return "audit failed without naming the signature"
    return ""


@case
def changed_files_invalidate_a_submission(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    box.run("submit", "--me", "poko-mute", "--id", "MUT-50", "--ran", "ctest", "--exit", "0")
    (box.root / "mute/hostcall.hpp").write_text("// edited after submit\n", encoding="utf-8")
    result = box.run("verify", "--me", "poko-verifier", "--id", "MUT-50", "--ran", "ctest")
    if result.returncode != 2:
        return f"verify of changed files exited {result.returncode}, expected 2"
    return ""


@case
def dead_seat_is_reaped(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run(
        "claim", "--me", "poko-engine", "--id", "ENG-40", "--files", "engine/rhi/vk.cpp",
        "--lease", "0.5",
    )
    time.sleep(1.2)
    board = box.run("board").stdout
    if "EXPIRED" not in board:
        return "board did not show the expired lease"
    box.run("reap")
    if (box.root / ".agent-sync/claims/ENG-40").exists():
        return "reap left the claim in place"
    out = box.run("next", "--me", "poko-engine", "--claim")
    if out.returncode != 0:
        return "the freed task was not claimable again"
    return ""


@case
def heartbeat_renews_the_lease(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    # Without the ping this lease dies at t+3s; with it, the claim must survive
    # past that point. The margins absorb interpreter start-up on each call.
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp", "--lease", "3")
    time.sleep(2.5)
    box.run("ping", "--me", "poko-mute", "--state", "implementing")
    time.sleep(1.2)
    board = box.run("board").stdout
    if "EXPIRED" in board:
        return "a ping did not renew the lease"
    return ""


@case
def message_reaches_only_its_target(box: Sandbox) -> str:
    join_all(box)
    # Joins are broadcasts, so each seat reads its backlog to empty first; only
    # then does a private message prove it went to one seat.
    for seat in ("poko-verifier", "poko-net"):
        for _ in range(4):
            if box.run("wait", "--me", seat, "--timeout", "0.5").returncode == 3:
                break
    box.run("say", "--me", "poko-mute", "--to", "poko-verifier", "--kind", "ask", "goldens?")
    hit = box.run("wait", "--me", "poko-verifier", "--timeout", "3")
    if hit.returncode != 0 or "goldens?" not in hit.stdout:
        return f"addressed seat did not receive the message ({hit.returncode})"
    miss = box.run("wait", "--me", "poko-net", "--timeout", "1")
    if miss.returncode != 3:
        return f"an unrelated seat received it (exit {miss.returncode})"
    return ""


@case
def parallel_seats_do_a_full_cycle(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)

    def work(seat: str) -> str:
        out = box.run("next", "--me", seat, "--claim")
        if out.returncode != 0:
            return ""
        task_id = out.stdout.split()[0]
        accept = next(
            (line.split("accept:", 1)[1].strip() for line in out.stdout.splitlines() if "accept:" in line),
            "ctest",
        )
        box.run("submit", "--me", seat, "--id", task_id, "--ran", accept, "--exit", "0")
        return task_id

    with ThreadPoolExecutor(max_workers=3) as pool:
        done = [task for task in pool.map(work, ("poko-mute", "poko-engine", "poko-tester")) if task]
    if len(done) != 2:
        return f"expected 2 concurrent tasks completed, got {sorted(done)}"
    for task_id in done:
        box.run("verify", "--me", "poko-verifier", "--id", task_id, "--ran", "re-ran acceptance")
    audit = box.run("audit")
    if f"{len(done)}/{len(done)}" not in audit.stdout:
        return f"audit did not confirm both: {audit.stdout.strip()[:90]}"
    return ""


@case
def deferred_work_is_not_handed_out(box: Sandbox) -> str:
    join_all(box)
    queue = box.root / ".agent-sync/queue.jsonl"
    queue.parent.mkdir(parents=True, exist_ok=True)
    row = {
        "id": "GAME-01",
        "what": "match a physical Android device",
        "lane": "GAME",
        "wave": 5,
        "status": "deferred",
        "reason": "wave 5: the game slice",
        "depends_on": [],
        "accept": "two phones see each other",
    }
    queue.write_text(json.dumps(row) + "\n", encoding="utf-8")
    out = box.run("next", "--me", "poko-engine", "--claim")
    if out.returncode == 0 or "GAME-01" in out.stdout:
        return f"a deferred task was offered: {out.stdout.strip()[:80]!r}"
    if "deferred" not in out.stdout:
        return "next did not say why nothing was offered"
    claim = box.run("claim", "--me", "poko-engine", "--id", "GAME-01", "--files", "game/x.gd")
    if claim.returncode != 6:
        return f"claiming deferred work exited {claim.returncode}, expected 6"
    return ""


@case
def a_break_hands_the_task_to_the_lane(box: Sandbox) -> str:
    join_all(box)
    queue_tasks(box)
    box.run("join", "--me", "poko-mute-2", "--role", "mute", "--quiet")
    box.run("claim", "--me", "poko-mute", "--id", "MUT-50", "--files", "mute/hostcall.hpp")
    brk = box.run("break", "--me", "poko-mute", "--minutes", "10", "--note", "parser half done")
    if "resting until" not in brk.stdout:
        return f"break did not rest the seat: {brk.stdout.strip()[:80]!r}"
    rest = box.run("next", "--me", "poko-mute", "--claim")
    if rest.returncode != 0 or "resting" not in rest.stdout:
        return f"a resting seat was still handed work: {rest.stdout.strip()[:80]!r}"
    taken = box.run("next", "--me", "poko-mute-2", "--claim")
    if taken.returncode != 0 or "MUT-50" not in taken.stdout:
        return f"the lane partner could not take the handoff: {taken.stdout.strip()[:90]!r}"
    if "parser half done" not in taken.stdout:
        return "the handoff note did not travel with the task"
    lease = (box.root / ".agent-sync/claims/MUT-50/lease.json").read_text(encoding="utf-8")
    if "poko-mute-2" not in lease:
        return "the claim did not move to the partner"
    back = box.run("resume", "--me", "poko-mute")
    if "taken while you rested" not in back.stdout:
        return f"resume did not report the takeover: {back.stdout.strip()[:80]!r}"
    return ""


@case
def thoughts_and_mood_are_shared(box: Sandbox) -> str:
    join_all(box)
    box.run("think", "--me", "poko-mute", "--mood", "stuck", "the label after a block vanishes")
    who = box.run("who").stdout
    if "stuck" not in who:
        return "who does not show the mood"
    log = box.run("log", "-n", "5").stdout
    if "thought" not in log or "label after a block" not in log:
        return "the thought did not reach the log"
    return ""


@case
def landed_dependencies_unblock_without_a_marker(box: Sandbox) -> str:
    join_all(box)
    queue = box.root / ".agent-sync/queue.jsonl"
    queue.parent.mkdir(parents=True, exist_ok=True)
    rows = [
        {"id": "MUT-60", "what": "lexer keyword table", "status": "ready", "landed": True,
         "depends_on": [], "accept": "keyword table matches"},
        {"id": "MUT-61", "what": "parser labels", "status": "ready", "depends_on": ["MUT-60"],
         "accept": "labels parse"},
    ]
    queue.write_text("\n".join(json.dumps(row) for row in rows) + "\n", encoding="utf-8")
    out = box.run("next", "--me", "poko-mute", "--claim")
    if out.returncode != 0 or "MUT-61" not in out.stdout:
        return f"a landed dependency still blocks: {out.stdout.strip()[:90]!r}"
    if "MUT-60" in out.stdout:
        return "a landed row was offered as work"
    return ""


CASES = [value for value in globals().values() if getattr(value, "is_case", False)]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args()
    passed = 0
    for fn in CASES:
        box = Sandbox()
        started = time.monotonic()
        try:
            failure = fn(box)
        except Exception as exc:  # a crashed scenario is a failed scenario
            failure = f"{type(exc).__name__}: {exc}"
        elapsed = time.monotonic() - started
        if failure:
            print(f"FAIL {fn.__name__:<42} {elapsed:5.2f}s  {failure}")
        else:
            passed += 1
            print(f"pass {fn.__name__:<42} {elapsed:5.2f}s")
        if args.verbose or failure:
            for line in (box.run("log", "-n", "3").stdout or "").splitlines()[:3]:
                print(f"     | {line}")
        shutil.rmtree(box.root, ignore_errors=True)
    total = len(CASES)
    print(f"\n{passed}/{total} cases pass ({passed / total:.0%})")
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())
