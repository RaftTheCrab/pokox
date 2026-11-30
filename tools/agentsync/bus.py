#!/usr/bin/env python3
"""Live agent bus for the PokoX team.

The history in .agent-sync/messages/ survives merges but is far too slow to talk
with. This is the fast lane: one append-only log every seat writes to and waits
on, plus presence, a roster of role seats, and file claims with expiring leases,
so twelve agents can share one tree without stepping on each other.

    bus.py join    --me poko-mute --role mute      # register a seat, print its card
    bus.py say     --me poko-mute --to poko-net --kind ask "text"
    bus.py think   --me poko-mute --mood focused "the parser drops a label after a block"
    bus.py wait    --me poko-net --timeout 30
    bus.py ping    --me poko-mute --state implementing
    bus.py who
    bus.py team                        # every seat, role, liveness, current task
    bus.py log     -n 20
    bus.py watch                       # live tail, for a human looking on
    bus.py claim   --me poko-mute --id MUT-40 --files a.cpp,b.hpp
    bus.py renew   --me poko-mute --id MUT-40
    bus.py break   --me poko-mute --minutes 20 --note "where I stopped, what is next"
    bus.py resume  --me poko-mute
    bus.py reap                        # release claims whose lease expired
    bus.py submit  --me poko-mute --id MUT-40 --commit <sha> --ran "ctest -R mute" --exit 0
    bus.py verify  --me poko-verifier --id MUT-40 --ran "ctest -R mute" --exit 0
    bus.py board
    bus.py next    --me poko-mute --claim
    bus.py lane    --role mute
    bus.py task add --me poko-mute --id MUT-50 --what "..." --accept "ctest -R mute"

Exit codes: wait 0 with messages on stdout, 3 on timeout; claim 2 when the task
is already taken, 5 when it is outside the seat's lanes, 6 when it is deferred
(it needs hardware, a store or the game slice, so nobody here can finish it);
verify 4 when the verifier is the implementer or no evidence was submitted.
Stdlib only, one JSON object per line, because several processes append to the
same file and a single short write is what stays intact.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import re
import sys
import time
from pathlib import Path

try:
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    from cryptography.hazmat.primitives import serialization

    HAVE_ED25519 = True
except ImportError:  # pragma: no cover - evidence still records a hash
    HAVE_ED25519 = False

from roster import DEFAULT_AGENTS, RETIRED_AGENTS, ROLES, ROLE_ORDER, SEATS, card, lanes_of

BUS_DIR_NAME = "bus"
LOG_NAME = "live.jsonl"
PRESENCE_NAME = "presence"
LOCK_TRIES = 40
LOCK_SLEEP = 0.025
WAIT_SLICE = 0.2
HEARTBEAT_EVERY = 2.0
DEFAULT_LEASE = 900.0
PRESENCE_TTL = 15.0
QUEUE_DOC = "docs/plan/02-work-queue.md"


def repo_root() -> Path:
    # POKO_ROOT lets the bus run against another checkout, which is also what
    # the smoke test uses so it never touches this tree's live state.
    override = os.environ.get("POKO_ROOT")
    return Path(override).resolve() if override else Path(__file__).resolve().parents[2]


def sync_dir(root: Path) -> Path:
    return root / ".agent-sync"


def bus_dir(root: Path) -> Path:
    return sync_dir(root) / BUS_DIR_NAME


def log_path(root: Path) -> Path:
    return bus_dir(root) / LOG_NAME


def cursor_path(root: Path, me: str) -> Path:
    return bus_dir(root) / f"cursor-{me}.json"


def presence_path(root: Path, me: str) -> Path:
    return bus_dir(root) / PRESENCE_NAME / f"{me}.json"


def registry_dir(root: Path) -> Path:
    return sync_dir(root) / "registry"


def ensure_dirs(root: Path) -> None:
    (bus_dir(root) / PRESENCE_NAME).mkdir(parents=True, exist_ok=True)


def now_stamp() -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def now_iso() -> str:
    return time.strftime("%H:%M:%S", time.localtime())


def append_line(path: Path, record: dict) -> None:
    """One short write per record, fsynced, so a reader never sees half a line
    and the peer sees the message the instant we return."""
    line = json.dumps(record, ensure_ascii=False, separators=(",", ":")) + "\n"
    data = line.encode("utf-8")
    if len(data) > 3800:
        raise SystemExit("message too long for one atomic append; split it")
    for attempt in range(LOCK_TRIES):
        try:
            with open(path, "ab", buffering=0) as handle:
                handle.write(data)
                os.fsync(handle.fileno())
            return
        except OSError:
            # The peer holds the file for the instant of its own append.
            if attempt == LOCK_TRIES - 1:
                raise
            time.sleep(LOCK_SLEEP)


def read_from(path: Path, offset: int) -> tuple[list[dict], int]:
    """Returns complete records plus the offset just past the last of them, so a
    partially written trailing line is re-read next time instead of dropped."""
    if not path.exists():
        return [], offset
    with open(path, "rb") as handle:
        handle.seek(offset)
        chunk = handle.read()
    records: list[dict] = []
    consumed = offset
    for raw in chunk.split(b"\n")[:-1]:
        consumed += len(raw) + 1
        if not raw.strip():
            continue
        try:
            records.append(json.loads(raw.decode("utf-8")))
        except json.JSONDecodeError:
            continue
    return records, consumed


def load_cursor(root: Path, me: str) -> int:
    path = cursor_path(root, me)
    if not path.exists():
        return 0
    try:
        return int(json.loads(path.read_text(encoding="utf-8")).get("offset", 0))
    except (OSError, ValueError, json.JSONDecodeError):
        return 0


def save_cursor(root: Path, me: str, offset: int) -> None:
    path = cursor_path(root, me)
    # A name unique per process, because two readers of the same agent (a wait
    # and a log replay, say) would otherwise replace one temp file at once and
    # one of them gets WinError 5.
    tmp = path.with_name(f".{path.name}.{os.getpid()}.tmp")
    payload = json.dumps({"agent": me, "offset": offset})
    for attempt in range(LOCK_TRIES):
        try:
            tmp.write_text(payload, encoding="utf-8")
            os.replace(tmp, path)
            return
        except OSError:
            if attempt == LOCK_TRIES - 1:
                # The cursor is a convenience, not state: losing it re-delivers
                # a message, which beats killing a wait a partner is using.
                try:
                    tmp.unlink()
                except OSError:
                    pass
                return
            time.sleep(LOCK_SLEEP)


def write_json_atomic(path: Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(f".{path.name}.{os.getpid()}.tmp")
    text = json.dumps(payload, ensure_ascii=False, indent=2, sort_keys=True)
    for attempt in range(LOCK_TRIES):
        try:
            tmp.write_text(text, encoding="utf-8")
            os.replace(tmp, path)
            return
        except OSError:
            if attempt == LOCK_TRIES - 1:
                try:
                    tmp.unlink()
                except OSError:
                    pass
                return
            time.sleep(LOCK_SLEEP)


def ping(root: Path, me: str, state: str, mood: str = "", resume_at: float = 0.0) -> None:
    """Advertise what I am doing. A break carries `resume_at` so the rest of the
    team can see when a resting seat is due back instead of guessing."""
    ensure_dirs(root)
    path = presence_path(root, me)
    previous = read_presence(root, me) or {}
    record = {
        "agent": me,
        "state": state,
        "at": now_stamp(),
        "epoch": time.time(),
        "mood": mood or previous.get("mood", ""),
        "resume_at": resume_at or (previous.get("resume_at", 0.0) if state == "resting" else 0.0),
    }
    write_json_atomic(path, record)
    renew_claims(root, me)


def read_presence(root: Path, me: str) -> dict | None:
    path = presence_path(root, me)
    if not path.exists():
        return None
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None


def describe_age(seconds: float) -> str:
    if seconds < 90:
        return f"{int(seconds)}s"
    if seconds < 5400:
        return f"{int(seconds / 60)}m"
    return f"{seconds / 3600:.1f}h"


# --- roster -----------------------------------------------------------------


def read_registry(root: Path, me: str) -> dict | None:
    path = registry_dir(root) / f"{me}.json"
    if not path.exists():
        return None
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None


def registry_agents(root: Path) -> list[str]:
    directory = registry_dir(root)
    found = sorted(entry.stem for entry in directory.glob("*.json")) if directory.exists() else []
    found = [name for name in found if name not in RETIRED_AGENTS]
    # Seats that have not joined yet still belong on the board: the roster is the
    # plan for the team, not a record of who happened to start first. A one-off
    # seat that joined under another name is kept so the board stays truthful.
    return found + [name for name in DEFAULT_AGENTS if name not in found]


def role_of(root: Path, me: str) -> str:
    record = read_registry(root, me)
    if record and record.get("role"):
        return str(record["role"])
    return SEATS.get(me, "")


def cmd_join(args: argparse.Namespace, root: Path) -> int:
    if args.role not in ROLES:
        print(f"unknown role {args.role!r}; known: {', '.join(ROLE_ORDER)}", file=sys.stderr)
        return 2
    ensure_dirs(root)
    existing = read_registry(root, args.me) or {}
    try:
        pubkey = public_key_b64(root, args.me) if HAVE_ED25519 else ""
    except (SystemExit, OSError, PermissionError):
        # A seat with no key can still work; it just cannot sign a verdict, and
        # audit reports that rather than pretending otherwise.
        pubkey = ""
    record = {
        "agent": args.me,
        "role": args.role,
        "lanes": lanes_of(args.role),
        "model": args.model or existing.get("model", ""),
        "budget_tokens": args.budget or existing.get("budget_tokens", 0),
        "pubkey": pubkey or existing.get("pubkey", ""),
        "joined": existing.get("joined") or now_stamp(),
        "rejoined": now_stamp() if existing else "",
    }
    write_json_atomic(registry_dir(root) / f"{args.me}.json", record)
    ping(root, args.me, "idle")
    append_message(
        root, args.me, "all", "status",
        f"{args.me} joined as {args.role} ({ROLES[args.role]['title']})",
    )
    # A seat starts listening from the moment it joins: replaying the whole
    # backlog to every new agent would bury its first real message.
    save_cursor(root, args.me, log_path(root).stat().st_size)
    if not args.quiet:
        print(card(args.role, args.me, open_lane_tasks(root, args.role)))
    return 0


# --- claims and leases ------------------------------------------------------


def claim_dir(root: Path) -> Path:
    return sync_dir(root) / "claims"


def lease_path(root: Path, task: str) -> Path:
    return claim_dir(root) / task / "lease.json"


def read_lease(root: Path, task: str) -> dict:
    path = lease_path(root, task)
    if path.exists():
        try:
            return json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            pass
    # A claim made by an older bus.py has no lease: treat it as live but never
    # renewable, so it cannot block a lane forever.
    fields = read_claim(root, task)
    return {"agent": fields.get("agent", "?"), "state": fields.get("state", "active"), "lease_until": 0.0}


def lease_left(root: Path, task: str) -> float:
    lease = read_lease(root, task)
    if not lease.get("lease_until"):
        return -1.0
    return float(lease["lease_until"]) - time.time()


def claim_state(root: Path, task: str) -> str:
    if not (claim_dir(root) / task).exists():
        return ""
    if lease_left(root, task) < 0:
        return "expired"
    return read_lease(root, task).get("state", "active")


def renew_claims(root: Path, me: str, task: str | None = None) -> int:
    """A heartbeat is also a lease renewal: a dead seat's lease runs out on its
    own, which is the only thing that frees a file when an agent stops mid-edit."""
    renewed = 0
    if not claim_dir(root).exists():
        return 0
    for entry in sorted(claim_dir(root).iterdir()):
        if not entry.is_dir():
            continue
        if task and entry.name != task:
            continue
        lease = read_lease(root, entry.name)
        if lease.get("agent") != me:
            continue
        lease["lease_until"] = time.time() + float(lease.get("lease", DEFAULT_LEASE))
        lease["renewed"] = now_stamp()
        write_json_atomic(lease_path(root, entry.name), lease)
        renewed += 1
    return renewed


def do_claim(root: Path, me: str, task: str, files: list[str], note: str,
             lease_seconds: float = DEFAULT_LEASE, force: bool = False) -> int:
    row = find_task(root, task)
    if is_deferred(row) and not force:
        print(
            f"{task} is deferred: {defer_reason(row)}. It stays queued until the owner "
            "opens its wave; pass --force to take it anyway.",
            file=sys.stderr,
        )
        return 6
    target = claim_dir(root) / task
    target.parent.mkdir(parents=True, exist_ok=True)
    role = role_of(root, me)
    lanes = lanes_of(role)
    lane = task.split("-")[0]
    if lanes and lane not in lanes and not force:
        print(
            f"{task} is in lane {lane}; {me} is {role} and owns {', '.join(lanes)}. "
            "Ask the lane owner, or pass --force to take an expired claim.",
            file=sys.stderr,
        )
        return 5
    try:
        os.mkdir(target)  # atomic: whoever creates the directory wins
    except FileExistsError:
        lease = read_lease(root, task)
        owner = lease.get("agent", "?")
        left = lease_left(root, task)
        if left > 0 and lease.get("state") == "handoff" and force:
            # A resting seat leaves its claim open on purpose: it names the files
            # and what is next, so whoever picks it up starts where it stopped.
            print(f"taking {task} over from {owner}: {lease.get('handoff_note') or 'handed off, no note'}")
            release_claim(root, task)
            os.mkdir(target)
            append_message(root, me, owner, "handoff-accepted", f"{task}: took over from {owner}")
        elif left > 0:
            print(f"{task} is already claimed by {owner} ({int(left)}s of lease left)", file=sys.stderr)
            return 2
        elif not force:
            print(f"{task} is claimed by {owner} but its lease expired; run `reap` or pass --force", file=sys.stderr)
            return 2
        else:
            print(f"taking {task} over from {owner} (lease expired)")
            release_claim(root, task)
            os.mkdir(target)
    lines = [
        f"agent: {me}",
        f"role: {role or '?'}",
        f"task: {task}",
        "state: active",
        f"started: {now_stamp()}",
        "files:",
        *(f"  {name}" for name in files),
    ]
    if note:
        lines.append("notes: |")
        lines.extend(f"  {line}" for line in note.splitlines())
    (target / "owner.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    write_json_atomic(
        lease_path(root, task),
        {
            "agent": me,
            "role": role,
            "task": task,
            "state": "active",
            "lease": lease_seconds,
            "lease_until": time.time() + lease_seconds,
            "started": now_stamp(),
        },
    )
    append_message(root, me, "all", "status", f"claimed {task} ({' '.join(files) or 'no files listed'})")
    print(f"claimed {task}")
    if files:
        print("  files: " + ", ".join(files))
    return 0


def read_claim(root: Path, task: str) -> dict[str, str]:
    path = claim_dir(root) / task / "owner.txt"
    fields: dict[str, str] = {}
    if not path.exists():
        return fields
    files: list[str] = []
    in_files = False
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if in_files and raw.startswith("  "):
            files.append(raw.strip())
            continue
        in_files = False
        if ":" in raw:
            key, _, value = raw.partition(":")
            key, value = key.strip(), value.strip()
            if key == "files":
                in_files = True
                continue
            fields[key] = value
    fields["_files"] = ",".join(files)
    return fields


def release_claim(root: Path, task: str) -> bool:
    """Internal release: no owner check, because the caller has already decided
    (the owner asked, the lease expired, or a verifier signed it)."""
    target = claim_dir(root) / task
    if not target.exists():
        return False
    for child in sorted(target.rglob("*"), reverse=True):
        if child.is_dir():
            child.rmdir()
        else:
            child.unlink()
    target.rmdir()
    return True


def do_release(root: Path, me: str, task: str) -> int:
    if not (claim_dir(root) / task).exists():
        print(f"{task} is not claimed")
        return 0
    owner = read_lease(root, task).get("agent", "")
    if owner and owner != me:
        print(f"{task} belongs to {owner}; not releasing it", file=sys.stderr)
        return 2
    release_claim(root, task)
    print(f"released {task}")
    return 0


def cmd_renew(args: argparse.Namespace, root: Path) -> int:
    if args.id:
        lease = read_lease(root, args.id)
        if lease.get("agent") != args.me:
            print(f"{args.id} is not yours to renew", file=sys.stderr)
            return 2
        lease["lease_until"] = time.time() + float(lease.get("lease", DEFAULT_LEASE))
        lease["renewed"] = now_stamp()
        write_json_atomic(lease_path(root, args.id), lease)
        print(f"renewed {args.id}")
        return 0
    count = renew_claims(root, args.me)
    print(f"renewed {count} claim(s)")
    return 0


def cmd_reap(args: argparse.Namespace, root: Path) -> int:
    if not claim_dir(root).exists():
        print("no claims")
        return 0
    dead = 0
    for entry in sorted(claim_dir(root).iterdir()):
        if not entry.is_dir():
            continue
        left = lease_left(root, entry.name)
        if left < 0:
            owner = read_lease(root, entry.name).get("agent", "?")
            release_claim(root, entry.name)
            append_message(root, "bus", "all", "status", f"released {entry.name}: {owner}'s lease expired")
            print(f"released {entry.name} ({owner}, lease expired)")
            dead += 1
    if not dead:
        print("nothing to reap: every claim has a live lease")
    return 0


# --- queue ------------------------------------------------------------------

def queue_path(root: Path) -> Path:
    return sync_dir(root) / "queue.jsonl"


def done_dir(root: Path) -> Path:
    return sync_dir(root) / "done"


def evidence_dir(root: Path, task: str) -> Path:
    return sync_dir(root) / "evidence" / task


def load_queue(root: Path) -> list[dict]:
    path = queue_path(root)
    if not path.exists():
        return []
    tasks = []
    for raw in path.read_text(encoding="utf-8").splitlines():
        raw = raw.strip()
        if not raw or raw.startswith("#"):
            continue
        try:
            tasks.append(json.loads(raw))
        except json.JSONDecodeError:
            continue
    return tasks


def is_done(root: Path, task: str) -> bool:
    return (done_dir(root) / task).exists()


def claim_owner(root: Path, task: str) -> str:
    if not (claim_dir(root) / task).exists():
        return ""
    return read_lease(root, task).get("agent", "?")


def blockers(root: Path, task: dict) -> list[str]:
    """A task is ready when every dependency is closed: a done marker, or a row
    the plan doc records as already implemented. A landed dependency is not
    verified work, so `team` marks it; the marker is still what closes a task."""
    waiting = []
    for dep in task.get("depends_on", []):
        if is_done(root, dep):
            continue
        if is_landed(find_task(root, dep) or {}):
            continue
        waiting.append(dep)
    return waiting


def find_task(root: Path, task_id: str) -> dict:
    for row in load_queue(root):
        if row.get("id") == task_id:
            return row
    return {}


def is_deferred(row: dict) -> bool:
    """Deferred rows are real plan work that no seat here can finish: they need a
    phone or a store account, or they sit behind the game slice. They stay in the
    queue so `team` keeps counting them, but `next` never offers one and `claim`
    refuses it unless the owner forces it."""
    return str(row.get("status", "")) == "deferred"


def defer_reason(row: dict) -> str:
    return str(row.get("reason") or "deferred: needs hardware, a store account or the game slice")


def is_landed(row: dict) -> bool:
    """The plan doc records work that already landed. Those rows are skipped by
    `next` too: re-doing a landed task wastes a seat, and a done marker from a
    later verify is still what counts."""
    return bool(row.get("landed"))


def lane_of(task: dict) -> str:
    return str(task.get("lane") or str(task.get("id", "")).split("-")[0])


def task_visible_to(root: Path, task: dict, role: str) -> bool:
    lanes = lanes_of(role)
    return not lanes or lane_of(task) in lanes


def open_lane_tasks(root: Path, role: str, limit: int = 6) -> list[tuple[str, str]]:
    rows = []
    for task in load_queue(root):
        task_id = task.get("id")
        if not task_id or is_done(root, task_id):
            continue
        if not task_visible_to(root, task, role):
            continue
        rows.append((task_id, str(task.get("what", ""))[:70]))
    return rows[:limit]


def cmd_task_add(args: argparse.Namespace, root: Path) -> int:
    existing = {row.get("id") for row in load_queue(root)}
    if args.id in existing:
        print(f"{args.id} is already in the queue", file=sys.stderr)
        return 2
    row = {
        "id": args.id,
        "what": args.what,
        "files": [item.strip() for item in args.files.split(",") if item.strip()],
        "accept": args.accept,
        "gated": bool(args.gated),
        "depends_on": [item.strip() for item in args.dep.split(",") if item.strip()],
        "added_by": args.me,
        "added": now_stamp(),
    }
    append_line(queue_path(root), row)
    print(f"queued {args.id} ({'gated' if args.gated else 'ungated'})")
    return 0


def cmd_next(args: argparse.Namespace, root: Path) -> int:
    tasks = load_queue(root)
    if not tasks:
        print("queue is empty")
        return 1
    presence = read_presence(root, args.me) or {}
    if presence.get("state") == "resting":
        resume_at = float(presence.get("resume_at") or 0.0)
        left = resume_at - time.time()
        if left > 0:
            until = time.strftime("%H:%M", time.localtime(resume_at))
            print(f"{args.me} is resting until {until} ({int(left // 60)}m left); "
                  f"`bus.py resume --me {args.me}` to come back early")
            return 0
    role = role_of(root, args.me)
    # A task that names me as its preferred owner is mine to take before anything
    # else; if none is ready, take whatever is ready in my lanes so nobody idles.
    ordered = [row for row in tasks if row.get("prefer") == args.me]
    ordered += [row for row in tasks if row.get("prefer") != args.me]
    skipped_lane = skipped_deferred = skipped_landed = 0
    blocked_ids: list[str] = []
    for task in ordered:
        task_id = task.get("id")
        if not task_id or is_done(root, task_id):
            continue
        if is_deferred(task):
            skipped_deferred += 1
            continue
        if is_landed(task):
            skipped_landed += 1
            continue
        if not task_visible_to(root, task, role):
            skipped_lane += 1
            continue
        owner = claim_owner(root, task_id)
        lease = read_lease(root, task_id) if owner else {}
        handed_off = bool(owner) and lease.get("state") == "handoff"
        if owner == args.me and args.claim:
            # Already mine: claiming is only for going from unclaimed to mine,
            # otherwise a held task would block the queue forever.
            continue
        if owner and owner != args.me and lease_left(root, task_id) > 0 and not handed_off:
            continue
        waiting = blockers(root, task)
        if waiting:
            blocked_ids.append(f"{task_id} waits on {', '.join(waiting[:3])}")
            continue
        files = list(lease.get("handoff_files") or task.get("files", []))
        print(f"{task_id}  {task.get('what', '')}" + (f"  [handed off by {owner}]" if handed_off else ""))
        if handed_off:
            print(f"  handoff: {lease.get('handoff_note', 'no note')}")
        if task.get("accept"):
            print(f"  accept: {task['accept']}")
        if files:
            print(f"  files: {', '.join(files)}")
        if args.claim:
            note = f"took over from {owner}: {lease.get('handoff_note', '')}" if handed_off else task.get("what", "")
            return do_claim(root, args.me, task_id, files, note, force=handed_off and owner != args.me)
        return 0
    hint = f" ({skipped_lane} ready task(s) belong to other seats)" if skipped_lane else ""
    if skipped_deferred:
        hint += f"; {skipped_deferred} deferred (needs a device, a store account or the game slice)"
    if skipped_landed:
        hint += f"; {skipped_landed} already landed per the plan doc"
    if blocked_ids:
        hint += f"; {len(blocked_ids)} blocked"
    print(f"nothing ready in {role or 'any'} lanes: done, claimed or blocked{hint}")
    for line in blocked_ids[:5]:
        print(f"  blocked: {line}")
    return 1


def cmd_lane(args: argparse.Namespace, root: Path) -> int:
    role = args.role or role_of(root, args.me)
    lanes = lanes_of(role)
    if not lanes:
        print(f"{role or args.me} owns no lane; lanes: {', '.join(ROLE_ORDER)}")
        return 0
    pattern = re.compile(r"^\s*[-*].{0,4}\*\*(" + "|".join(lanes) + r")-(\d+)")
    rows: list[tuple[str, str]] = []
    doc = root / QUEUE_DOC
    if doc.exists():
        for raw in doc.read_text(encoding="utf-8", errors="replace").splitlines():
            match = pattern.match(raw)
            if not match:
                continue
            text = raw.strip().lstrip("-* ").replace("**", " ")
            rows.append((f"{match.group(1)}-{match.group(2)}", re.sub(r"\s+", " ", text)[:140]))
    print(f"{role}: lanes {', '.join(lanes)} — latest in the plan doc")
    if not rows:
        print("  (no plan lines yet for these lanes)")
    for task_id, text in rows[-10:]:
        print(f"  {task_id:<9} {text}")
    queued = [row for row in load_queue(root) if lane_of(row) in lanes and not is_done(root, row.get("id", ""))]
    print(f"queue: {len(queued)} open, {len(rows)} plan mentions")
    for row in queued[:10]:
        print(f"  queued  {row['id']:<9} {str(row.get('what', ''))[:110]}")
    return 0


# --- submit, verify, done ---------------------------------------------------

def diff_fingerprint(files: list[str]) -> str:
    digest = hashlib.sha256()
    for name in sorted(files):
        digest.update(name.encode("utf-8"))
        try:
            digest.update(Path(name).read_bytes())
        except OSError:
            digest.update(b"<missing>")
    return digest.hexdigest()


# --- signing ----------------------------------------------------------------


def key_dir(root: Path) -> Path:
    """Seat keys never live in the tracked tree: a private key under a committed
    path would let anyone with the repo sign as any seat. `POKO_HOME` moves them
    somewhere of your choosing; the default is a gitignored directory here."""
    override = os.environ.get("POKO_HOME")
    return Path(override) / "agents" if override else sync_dir(root) / "keys"


def key_path(root: Path, me: str) -> Path:
    return key_dir(root) / f"{me}.ed25519"


def load_or_create_key(root: Path, me: str) -> "Ed25519PrivateKey":
    if not HAVE_ED25519:
        raise SystemExit("signing needs the `cryptography` package (pip install cryptography)")
    path = key_path(root, me)
    if path.exists():
        return serialization.load_pem_private_key(path.read_bytes(), password=None)
    path.parent.mkdir(parents=True, exist_ok=True)
    key = Ed25519PrivateKey.generate()
    pem = key.private_bytes(
        serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8,
        serialization.NoEncryption(),
    )
    path.write_bytes(pem)
    try:
        os.chmod(path, 0o600)
    except OSError:
        pass
    return key


def public_key_b64(root: Path, me: str) -> str:
    key = load_or_create_key(root, me)
    raw = key.public_key().public_bytes(
        serialization.Encoding.Raw, serialization.PublicFormat.Raw
    )
    return base64.b64encode(raw).decode("ascii")


def canonical(payload: dict) -> bytes:
    """The signed bytes: every field that makes the verdict mean something, and
    nothing that changes when the file is rewritten."""
    fields = ("task", "implementer", "verifier", "commit", "fingerprint", "ran", "exit", "at")
    ordered = {name: payload.get(name, "") for name in fields}
    return json.dumps(ordered, sort_keys=True, separators=(",", ":")).encode("utf-8")


def sign_payload(root: Path, me: str, payload: dict) -> str:
    signature = load_or_create_key(root, me).sign(canonical(payload))
    return base64.b64encode(signature).decode("ascii")


def check_signature(verifier: str, payload: dict, signature_b64: str, pubkey_b64: str) -> bool:
    """Verifies against the published key, not a local private key, so a gate
    seat's verdict can be checked on a machine that never held its key."""
    if not HAVE_ED25519 or not signature_b64 or not pubkey_b64:
        return False
    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

        raw = base64.b64decode(signature_b64)
        key = Ed25519PublicKey.from_public_bytes(base64.b64decode(pubkey_b64))
        key.verify(raw, canonical(payload))
        return True
    except Exception:
        return False


def cmd_submit(args: argparse.Namespace, root: Path) -> int:
    lease = read_lease(root, args.id)
    if lease.get("agent") != args.me:
        print(f"{args.id} is not your claim; only its owner can submit it", file=sys.stderr)
        return 2
    if args.exit != 0:
        print("a submission with a failing acceptance command is not a submission", file=sys.stderr)
        return 2
    fields = read_claim(root, args.id)
    files = [name for name in fields.get("_files", "").split(",") if name]
    record = {
        "task": args.id,
        "agent": args.me,
        "commit": args.commit,
        "ran": args.ran,
        "exit": args.exit,
        "note": args.note,
        "files": files,
        "fingerprint": diff_fingerprint(files),
        "at": now_stamp(),
    }
    write_json_atomic(evidence_dir(root, args.id) / f"{int(time.time())}.json", record)
    lease["state"] = "submitted"
    lease["commit"] = args.commit
    write_json_atomic(lease_path(root, args.id), lease)
    append_message(
        root, args.me, "all", "review-request",
        f"{args.id} submitted (commit {args.commit or 'none'}); ran: {args.ran}; waiting for a verifier",
    )
    print(f"submitted {args.id}; fingerprint {record['fingerprint'][:12]}")
    return 0


def latest_evidence(root: Path, task: str) -> dict | None:
    directory = evidence_dir(root, task)
    if not directory.exists():
        return None
    files = sorted(directory.glob("*.json"))
    if not files:
        return None
    try:
        return json.loads(files[-1].read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None


def cmd_verify(args: argparse.Namespace, root: Path) -> int:
    task_dir = claim_dir(root) / args.id
    if not task_dir.exists():
        print(f"{args.id} is not claimed; nothing to verify", file=sys.stderr)
        return 2
    owner = read_lease(root, args.id).get("agent", "")
    if owner == args.me:
        print("an implementer cannot verify their own work; a gate seat signs it", file=sys.stderr)
        return 4
    evidence = latest_evidence(root, args.id)
    if evidence is None:
        print(f"{args.id} has no submitted evidence; the owner must `submit` first", file=sys.stderr)
        return 4
    if args.exit != 0:
        append_message(
            root, args.me, owner, "review",
            f"{args.id} refused: my run of `{args.ran}` exited {args.exit}",
        )
        print(f"refused {args.id}: acceptance command exited {args.exit}")
        return 2
    files = list(evidence.get("files", []))
    fingerprint = diff_fingerprint(files)
    if files and fingerprint != evidence.get("fingerprint"):
        append_message(
            root, args.me, owner, "review",
            f"{args.id} refused: tree no longer matches the submitted diff",
        )
        print(f"refused {args.id}: the files changed after submission", file=sys.stderr)
        return 2
    done_dir(root).mkdir(parents=True, exist_ok=True)
    (done_dir(root) / args.id).write_text(
        f"agent: {owner}\nverifier: {args.me}\nid: {args.id}\n"
        f"commit: {evidence.get('commit', '')}\nfingerprint: {fingerprint}\n"
        f"ran: {args.ran}\nverified_exit: {args.exit}\n"
        f"submitted: {evidence.get('at', '')}\nat: {now_stamp()}\nnote: {args.note}\n",
        encoding="utf-8",
    )
    payload = {
        "task": args.id,
        "implementer": owner,
        "verifier": args.me,
        "commit": evidence.get("commit", ""),
        "fingerprint": fingerprint,
        "ran": args.ran,
        "exit": args.exit,
        "at": now_stamp(),
    }
    try:
        payload["pubkey"] = public_key_b64(root, args.me)
        payload["sig"] = sign_payload(root, args.me, payload)
        payload["sig_alg"] = "ed25519"
    except (SystemExit, OSError, PermissionError) as exc:
        # Unsigned is still recorded, but says so, so audit can tell the
        # difference between a verdict and an assertion.
        payload["sig_alg"] = f"unsigned ({exc})"
    write_json_atomic(evidence_dir(root, args.id) / "attestation.json", payload)
    release_claim(root, args.id)
    append_message(root, args.me, "all", "done", f"{args.id} verified by {args.me} (`{args.ran}` exit 0)")
    print(f"verified {args.id} — verdict recorded for {owner}")
    return 0


def cmd_done(args: argparse.Namespace, root: Path) -> int:
    """Ungated tasks may be closed by their owner. A gated task needs a verifier
    who is not the implementer, and evidence to sign."""
    row = next((item for item in load_queue(root) if item.get("id") == args.id), {})
    owner = claim_owner(root, args.id)
    if row.get("gated"):
        if not args.verified_by or args.verified_by == owner:
            print(
                f"{args.id} is gated: it needs `verify` from a seat other than {owner or 'the owner'}",
                file=sys.stderr,
            )
            return 4
    done_dir(root).mkdir(parents=True, exist_ok=True)
    (done_dir(root) / args.id).write_text(
        f"agent: {args.me}\nid: {args.id}\ncommit: {args.commit or ''}\n"
        f"verified_by: {args.verified_by or ''}\nat: {now_stamp()}\nnote: {args.note}\n",
        encoding="utf-8",
    )
    if owner == args.me:
        release_claim(root, args.id)
    append_message(root, args.me, "all", "done", f"{args.id} done: {args.note or 'no note'}")
    print(f"done {args.id}")
    return 0


# --- views ------------------------------------------------------------------

def cmd_audit(args: argparse.Namespace, root: Path) -> int:
    """Re-checks every finished task against its signature and the roster, which
    is what makes `done` a claim someone can trust rather than a note."""
    if not done_dir(root).exists():
        print("nothing has been finished yet")
        return 0
    bad = 0
    checked = 0
    for entry in sorted(done_dir(root).iterdir()):
        if not entry.is_file():
            continue
        checked += 1
        task = entry.name
        attestation = evidence_dir(root, task) / "attestation.json"
        if not attestation.exists():
            print(f"FAIL {task:<10} closed without an attestation (done --verified-by only)")
            bad += 1
            continue
        try:
            payload = json.loads(attestation.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            print(f"FAIL {task:<10} attestation is unreadable")
            bad += 1
            continue
        problems = []
        if payload.get("implementer") == payload.get("verifier"):
            problems.append("verified by its own implementer")
        if payload.get("sig_alg") != "ed25519":
            problems.append(f"not signed ({payload.get('sig_alg', 'no alg')})")
        elif not check_signature(
            str(payload.get("verifier", "")),
            payload,
            str(payload.get("sig", "")),
            str(payload.get("pubkey", "")),
        ):
            problems.append("signature does not match the attestation")
        registered = read_registry(root, str(payload.get("verifier", ""))) or {}
        if registered.get("pubkey") and registered["pubkey"] != payload.get("pubkey"):
            problems.append("signer is not the key the roster holds for that seat")
        if problems:
            print(f"FAIL {task:<10} " + "; ".join(problems))
            bad += 1
        else:
            print(
                f"PASS {task:<10} {payload.get('implementer')} -> "
                f"{payload.get('verifier')} · {payload.get('ran')} · "
                f"{str(payload.get('commit', ''))[:8]}"
            )
    print(f"\n{checked - bad}/{checked} attestations check out")
    return 0 if bad == 0 else 1


def board(root: Path) -> int:
    root_claims = claim_dir(root)
    if not root_claims.exists():
        print("no claims")
        return 0
    rows = []
    for entry in sorted(root_claims.iterdir()):
        if not entry.is_dir():
            continue
        fields = read_claim(root, entry.name)
        left = lease_left(root, entry.name)
        rows.append(
            (
                entry.name,
                read_lease(root, entry.name).get("agent", fields.get("agent", "?")),
                claim_state(root, entry.name),
                f"{int(left)}s" if left > 0 else "EXPIRED",
                fields.get("_files", ""),
            )
        )
    if not rows:
        print("no claims")
        return 0
    width = max(len(row[0]) for row in rows)
    for task, agent, state, left, files in rows:
        print(f"{task:<{width}}  {agent:<17} {state:<10} lease {left:<8}")
        if files:
            print(f"{'':<{width}}  files: {files}")
    return 0


def single_line(text: str) -> str:
    return " / ".join(part.strip() for part in text.splitlines() if part.strip())


def append_message(root: Path, me: str, to: str, kind: str, text: str) -> None:
    ensure_dirs(root)
    append_line(
        log_path(root),
        {"t": now_stamp(), "from": me, "to": to, "kind": kind, "text": single_line(text)},
    )


def cmd_say(args: argparse.Namespace, root: Path) -> int:
    append_message(root, args.me, args.to, args.kind, args.text)
    ping(root, args.me, args.state or "active")
    return 0


def cmd_say_file(args: argparse.Namespace, root: Path) -> int:
    text = Path(args.path).read_text(encoding="utf-8")
    append_message(root, args.me, args.to, args.kind, text)
    ping(root, args.me, args.state or "active")
    return 0


def cmd_think(args: argparse.Namespace, root: Path) -> int:
    """Share the reasoning, not just the conclusion. A thought is a normal bus
    message with kind `thought`, so it shows up in `log`, `watch` and `wait`."""
    append_message(root, args.me, args.to, "thought", args.text)
    ping(root, args.me, args.state or "thinking", mood=args.mood)
    return 0


def cmd_break(args: argparse.Namespace, root: Path) -> int:
    """Step away without dropping the work. The claim stays (so nobody edits the
    files underneath the rest) but is marked `handoff`: the note and file list go
    into the lease and into a bus message, and another seat in the lane may pick
    it up while the lease runs."""
    if args.minutes <= 0:
        print("--minutes must be positive", file=sys.stderr)
        return 2
    resume_at = time.time() + args.minutes * 60
    mine = []
    if claim_dir(root).exists():
        for entry in sorted(claim_dir(root).iterdir()):
            if not entry.is_dir():
                continue
            lease = read_lease(root, entry.name)
            if lease.get("agent") != args.me:
                continue
            files = [name for name in (read_claim(root, entry.name).get("_files") or "").split(",") if name]
            lease["state"] = "handoff"
            lease["handoff_note"] = args.note or "no note: see the last bus message"
            lease["handoff_files"] = files
            lease["handed_off"] = now_stamp()
            write_json_atomic(lease_path(root, entry.name), lease)
            mine.append(entry.name)
            append_message(
                root,
                args.me,
                "all",
                "handoff",
                f"{entry.name} is free to take: {lease['handoff_note']}"
                + (f" (files: {', '.join(files)})" if files else ""),
            )
    ping(root, args.me, "resting", mood=args.mood, resume_at=resume_at)
    until = time.strftime("%H:%M", time.localtime(resume_at))
    if mine:
        print(f"resting until {until}; handed off {', '.join(mine)} (claims stay live for the lane)")
    else:
        print(f"resting until {until}; no claims held")
    return 0


def cmd_resume(args: argparse.Namespace, root: Path) -> int:
    """Come back. Work taken over while resting is named, so the seat re-reads the
    bus and re-claims instead of assuming it still owns the files."""
    mine = []
    if claim_dir(root).exists():
        for entry in sorted(claim_dir(root).iterdir()):
            if not entry.is_dir():
                continue
            lease = read_lease(root, entry.name)
            if lease.get("agent") == args.me and lease.get("state") == "handoff":
                mine.append(entry.name)
    taken = []
    path = log_path(root)
    if path.exists():
        records, _ = read_from(path, 0)
        taken = [
            str(record.get("text", "")).split(":")[0].strip()
            for record in records[-400:]
            if record.get("kind") == "handoff-accepted" and record.get("to") == args.me
        ]
    ping(root, args.me, "idle", mood=args.mood)
    if mine:
        print(f"back; still handed off by you: {', '.join(mine)}")
    if taken:
        print(f"taken while you rested, re-read the bus: {', '.join(taken[-5:])}")
    if not mine and not taken:
        print("back; no open handoffs")
    return 0


def cmd_wait(args: argparse.Namespace, root: Path) -> int:
    ensure_dirs(root)
    path = log_path(root)
    offset = 0 if args.from_start else load_cursor(root, args.me)
    started = time.monotonic()
    last_ping = 0.0
    seen = 0
    while True:
        records, offset = read_from(path, offset)
        save_cursor(root, args.me, offset)
        for record in records:
            if record.get("from") == args.me:
                continue
            target = record.get("to", "all")
            if target not in ("all", args.me):
                continue
            if args.kind and record.get("kind") != args.kind:
                continue
            print(
                f"[{now_iso()}] {record.get('from')} -> {target} "
                f"({record.get('kind', 'note')}): {record.get('text', '')}"
            )
            seen += 1
        if seen:
            return 0
        elapsed = time.monotonic() - started
        if args.timeout and elapsed >= args.timeout:
            ping(root, args.me, "idle")
            return 3
        if elapsed - last_ping >= HEARTBEAT_EVERY:
            ping(root, args.me, "waiting")
            last_ping = elapsed
        time.sleep(WAIT_SLICE)


def cmd_ping(args: argparse.Namespace, root: Path) -> int:
    ensure_dirs(root)
    ping(root, args.me, args.state)
    return 0


def liveness(root: Path, name: str) -> tuple[str, float]:
    record = read_presence(root, name)
    if not record:
        return "absent", float("inf")
    age = max(0.0, time.time() - float(record.get("epoch", 0)))
    return ("live" if age < PRESENCE_TTL else "quiet"), age


def presence_bits(record: dict) -> tuple[str, str]:
    """What a seat is doing and how it feels, in two short columns."""
    state = str(record.get("state", "-")) or "-"
    resume_at = float(record.get("resume_at") or 0.0)
    if state == "resting" and resume_at:
        left = int((resume_at - time.time()) // 60) + 1
        state = f"resting {left}m" if resume_at > time.time() else "resting"
    mood = str(record.get("mood", "")) or "-"
    return state, mood


def cmd_who(args: argparse.Namespace, root: Path) -> int:
    agents = args.agents.split(",") if args.agents else registry_agents(root)
    if not (bus_dir(root) / PRESENCE_NAME).exists():
        print("no presence yet")
        return 0
    for name in agents:
        record = read_presence(root, name)
        role = role_of(root, name) or "-"
        if not record:
            print(f"{name:<18} {role:<11} {'absent':<7} {'-':<12} {'-':<10} -")
            continue
        status, age = liveness(root, name)
        state, mood = presence_bits(record)
        print(f"{name:<18} {role:<11} {status:<7} {state:<12} {mood:<10} {describe_age(age)}")
    return 0


def cmd_team(args: argparse.Namespace, root: Path) -> int:
    claims = {}
    if claim_dir(root).exists():
        for entry in sorted(claim_dir(root).iterdir()):
            if entry.is_dir():
                claims.setdefault(read_lease(root, entry.name).get("agent", "?"), []).append(entry.name)
    resting = 0
    for name in registry_agents(root):
        record = read_presence(root, name) or {}
        if record.get("state") == "resting" and float(record.get("resume_at") or 0) > time.time():
            resting += 1
    print(
        f"{len(registry_agents(root))} seats · {len([c for c in claims.values() for _ in c])} claims"
        + (f" · {resting} resting" if resting else "")
        + "\n"
    )
    for name in registry_agents(root):
        role = role_of(root, name) or "-"
        status, age = liveness(root, name)
        record = read_presence(root, name) or {}
        state, mood = presence_bits(record) if status == "live" or record else ("-", "-")
        mine = ", ".join(claims.get(name, [])) or "-"
        lanes = ",".join(lanes_of(role)) or "-"
        print(f"{name:<18} {role:<11} {status:<7} {state:<12} {mood:<10} lanes {lanes:<18} {mine}")
    queue = load_queue(root)
    if queue:
        open_rows = [row for row in queue if not is_done(root, row.get("id", ""))]
        deferred = [row for row in open_rows if is_deferred(row)]
        landed = [row for row in open_rows if not is_deferred(row) and is_landed(row)]
        ready = [row for row in open_rows if not is_deferred(row) and not is_landed(row)]
        waves = {}
        for row in ready:
            wave = row.get("wave", "?")
            waves[wave] = waves.get(wave, 0) + 1
        wave_text = " ".join(f"w{w}:{n}" for w, n in sorted(waves.items(), key=lambda item: str(item[0])))
        print(
            f"\nqueue: {len(queue)} rows · {len(ready)} ready"
            f" · {len(deferred)} deferred · {len(landed)} landed per doc"
        )
        if wave_text:
            print(f"  ready by wave: {wave_text}")
        for row in ready[:8]:
            waiting = blockers(root, row)
            owner = claim_owner(root, row.get("id", "")) or "unclaimed"
            mark = "blocked" if waiting else owner
            print(f"  {row.get('id', ''):<9} {mark:<17} {str(row.get('what', ''))[:60]}")
        if deferred:
            print(f"  deferred (owner-only until their wave opens): {len(deferred)}")
    return 0


def cmd_registry(args: argparse.Namespace, root: Path) -> int:
    for role in ROLE_ORDER:
        spec = ROLES[role]
        seats = [name for name, seat in SEATS.items() if seat == role]
        joined = [name for name in seats if read_registry(root, name)]
        print(
            f"{role:<11} {spec['title']:<34} lanes {','.join(spec['lanes']) or '-':<22} "
            f"seats {','.join(seats) or '-'} ({len(joined)} joined)"
        )
    return 0


def cmd_log(args: argparse.Namespace, root: Path) -> int:
    path = log_path(root)
    if not path.exists():
        print("no messages yet")
        return 0
    records, _ = read_from(path, 0)
    for record in records[-args.n :]:
        print(
            f"[{record.get('t', '?')}] {record.get('from', '?')} -> "
            f"{record.get('to', 'all')} ({record.get('kind', 'note')}): "
            f"{record.get('text', '')}"
        )
    return 0


def cmd_watch(args: argparse.Namespace, root: Path) -> int:
    ensure_dirs(root)
    path = log_path(root)
    offset = 0
    print(f"watching {path} — ctrl-c to stop")
    try:
        while True:
            records, offset = read_from(path, offset)
            for record in records:
                print(
                    f"[{record.get('t', '?')}] {record.get('from', '?')} -> "
                    f"{record.get('to', 'all')} ({record.get('kind', 'note')}): "
                    f"{record.get('text', '')}"
                )
                sys.stdout.flush()
            time.sleep(WAIT_SLICE)
    except KeyboardInterrupt:
        return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    join = sub.add_parser("join", help="register a seat and print its role card")
    join.add_argument("--me", required=True)
    join.add_argument("--role", required=True, choices=ROLE_ORDER)
    join.add_argument("--model", default="")
    join.add_argument("--budget", type=int, default=0, help="token budget for the session")
    join.add_argument("--quiet", action="store_true", help="register without printing the card")
    join.set_defaults(func=cmd_join)

    say = sub.add_parser("say", help="append one message to the live log")
    say.add_argument("--me", required=True)
    say.add_argument("--to", default="all")
    say.add_argument("--kind", default="note")
    say.add_argument("--state", default=None)
    say.add_argument("text")
    say.set_defaults(func=cmd_say)

    say_file = sub.add_parser("say-file", help="say the contents of a file")
    say_file.add_argument("--me", required=True)
    say_file.add_argument("--to", default="all")
    say_file.add_argument("--kind", default="note")
    say_file.add_argument("--state", default=None)
    say_file.add_argument("path")
    say_file.set_defaults(func=cmd_say_file)

    wait = sub.add_parser("wait", help="block until a message for me arrives")
    wait.add_argument("--me", required=True)
    wait.add_argument("--timeout", type=float, default=60.0)
    wait.add_argument("--kind", default=None)
    wait.add_argument("--from-start", action="store_true")
    wait.set_defaults(func=cmd_wait)

    pingp = sub.add_parser("ping", help="advertise what I am doing (also renews my leases)")
    pingp.add_argument("--me", required=True)
    pingp.add_argument(
        "--state",
        default="active",
        choices=[
            "active",
            "waiting",
            "implementing",
            "reviewing",
            "blocked",
            "idle",
            "thinking",
            "resting",
        ],
    )
    pingp.set_defaults(func=cmd_ping)

    think = sub.add_parser("think", help="share a thought and a mood with the team")
    think.add_argument("--me", required=True)
    think.add_argument("--to", default="all")
    think.add_argument("--mood", default="")
    think.add_argument("--state", default="thinking")
    think.add_argument("text")
    think.set_defaults(func=cmd_think)

    brk = sub.add_parser("break", help="rest for a while and hand my claims to the lane")
    brk.add_argument("--me", required=True)
    brk.add_argument("--minutes", type=int, default=15)
    brk.add_argument("--note", default="", help="where I stopped and what is next")
    brk.add_argument("--mood", default="")
    brk.set_defaults(func=cmd_break)

    resume = sub.add_parser("resume", help="come back from a break")
    resume.add_argument("--me", required=True)
    resume.add_argument("--mood", default="")
    resume.set_defaults(func=cmd_resume)

    who = sub.add_parser("who", help="who is around, their role, and what are they doing")
    who.add_argument("--agents", default=None)
    who.set_defaults(func=cmd_who)

    team = sub.add_parser("team", help="every seat: role, liveness, state, current task")
    team.set_defaults(func=cmd_team)

    reg = sub.add_parser("roles", help="the roster: roles, lanes, seats")
    reg.set_defaults(func=cmd_registry)

    log = sub.add_parser("log", help="replay the log")
    log.add_argument("-n", type=int, default=20)
    log.set_defaults(func=cmd_log)

    watch = sub.add_parser("watch", help="live tail for a human")
    watch.set_defaults(func=cmd_watch)

    claim = sub.add_parser("claim", help="take a task (atomic, with a lease)")
    claim.add_argument("--me", required=True)
    claim.add_argument("--id", required=True)
    claim.add_argument("--files", default="")
    claim.add_argument("--note", default="")
    claim.add_argument("--lease", type=float, default=DEFAULT_LEASE, help="seconds until the claim frees itself")
    claim.add_argument("--force", action="store_true", help="take over an expired claim")
    claim.set_defaults(
        func=lambda a, r: do_claim(
            r,
            a.me,
            a.id,
            [item.strip() for item in a.files.split(",") if item.strip()],
            a.note,
            a.lease,
            a.force,
        )
    )

    release = sub.add_parser("release", help="give a task back")
    release.add_argument("--me", required=True)
    release.add_argument("--id", required=True)
    release.set_defaults(func=lambda a, r: do_release(r, a.me, a.id))

    renew = sub.add_parser("renew", help="extend one claim, or all of mine")
    renew.add_argument("--me", required=True)
    renew.add_argument("--id", default="")
    renew.set_defaults(func=cmd_renew)

    reap = sub.add_parser("reap", help="release claims whose lease expired")
    reap.set_defaults(func=cmd_reap)

    submit = sub.add_parser("submit", help="hand a claimed task to a verifier with evidence")
    submit.add_argument("--me", required=True)
    submit.add_argument("--id", required=True)
    submit.add_argument("--commit", default="")
    submit.add_argument("--ran", required=True, help="the acceptance command you ran")
    submit.add_argument("--exit", type=int, default=0)
    submit.add_argument("--note", default="")
    submit.set_defaults(func=cmd_submit)

    verify = sub.add_parser("verify", help="re-run acceptance and sign a submitted task")
    verify.add_argument("--me", required=True)
    verify.add_argument("--id", required=True)
    verify.add_argument("--ran", required=True)
    verify.add_argument("--exit", type=int, default=0)
    verify.add_argument("--note", default="")
    verify.set_defaults(func=cmd_verify)

    boardp = sub.add_parser("board", help="every claim, owner, state and lease")
    boardp.set_defaults(func=lambda a, r: board(r))

    nxt = sub.add_parser("next", help="the first ready, unclaimed task in my lanes")
    nxt.add_argument("--me", required=True)
    nxt.add_argument("--claim", action="store_true")
    nxt.set_defaults(func=lambda a, r: cmd_next(a, r))

    lane = sub.add_parser("lane", help="my lanes, what the plan says, what is queued")
    lane.add_argument("--me", default="")
    lane.add_argument("--role", default="")
    lane.set_defaults(func=cmd_lane)

    task = sub.add_parser("task", help="queue operations")
    task_sub = task.add_subparsers(dest="task_command", required=True)
    task_add = task_sub.add_parser("add", help="append one task to the queue")
    task_add.add_argument("--me", required=True)
    task_add.add_argument("--id", required=True)
    task_add.add_argument("--what", required=True)
    task_add.add_argument("--files", default="")
    task_add.add_argument("--accept", required=True, help="the command a verifier will run")
    task_add.add_argument("--dep", default="")
    task_add.add_argument("--gated", action="store_true", help="needs a verifier that is not the owner")
    task_add.set_defaults(func=cmd_task_add)

    donep = sub.add_parser("done", help="mark a task done and release the claim")
    donep.add_argument("--me", required=True)
    donep.add_argument("--id", required=True)
    donep.add_argument("--commit", default="")
    donep.add_argument("--note", default="")
    donep.add_argument("--verified-by", default="", help="required for gated tasks")
    donep.set_defaults(func=cmd_done)

    audit = sub.add_parser("audit", help="re-check every finished task's signature")
    audit.set_defaults(func=cmd_audit)

    args = parser.parse_args(argv)
    try:
        return args.func(args, repo_root())
    except BrokenPipeError:
        # The reader (a pager, `head`, a TUI) left early. That is not an error,
        # and Windows reports it as EINVAL rather than EPIPE.
        try:
            sys.stdout.close()
        except OSError:
            pass
        return 0
    except OSError as exc:
        if getattr(exc, "errno", None) in (22, 32):
            return 0
        raise


if __name__ == "__main__":
    sys.exit(main())
