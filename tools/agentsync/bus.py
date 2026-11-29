#!/usr/bin/env python3
"""Live agent bus for the two agents working this tree.

The history in .agent-sync/messages/ survives merges but is far too slow to talk
with. This is the fast lane: one append-only log both agents write to and wait
on, plus presence and claims, so each side knows what the other is doing.

    bus.py say     --me poko-agent --to antigravity-agent --kind ask "text"
    bus.py wait    --me antigravity-agent --timeout 30
    bus.py ping    --me poko-agent --state implementing
    bus.py who
    bus.py log     -n 20
    bus.py watch                       # live tail, for a human looking on
    bus.py claim   --me poko-agent --id ENG-40 --files a.cpp,b.hpp
    bus.py release --me poko-agent --id ENG-40
    bus.py board

Exit codes: wait 0 with messages on stdout, 3 on timeout; claim 2 when the task
is already taken. Stdlib only, one JSON object per line, because two processes
append to the same file and a single short write is what stays intact.
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import time
from pathlib import Path

BUS_DIR_NAME = "bus"
LOG_NAME = "live.jsonl"
PRESENCE_NAME = "presence"
LOCK_TRIES = 40
LOCK_SLEEP = 0.025
WAIT_SLICE = 0.2
HEARTBEAT_EVERY = 2.0


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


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


def ping(root: Path, me: str, state: str) -> None:
    ensure_dirs(root)
    path = presence_path(root, me)
    tmp = path.with_name(f".{path.name}.{os.getpid()}.tmp")
    payload = json.dumps(
        {"agent": me, "state": state, "at": now_stamp(), "epoch": time.time()},
        ensure_ascii=False,
    )
    for attempt in range(LOCK_TRIES):
        try:
            tmp.write_text(payload, encoding="utf-8")
            os.replace(tmp, path)
            return
        except OSError:
            # Losing a heartbeat costs one 'quiet' reading; it must never throw
            # out of a wait loop the partner is relying on.
            if attempt == LOCK_TRIES - 1:
                try:
                    tmp.unlink()
                except OSError:
                    pass
                return
            time.sleep(LOCK_SLEEP)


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


def claim_dir(root: Path) -> Path:
    return sync_dir(root) / "claims"


def do_claim(root: Path, me: str, task: str, files: list[str], note: str) -> int:
    target = claim_dir(root) / task
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        os.mkdir(target)  # atomic: whoever creates the directory wins
    except FileExistsError:
        owner = (target / "owner.txt").read_text(encoding="utf-8", errors="replace")
        print(f"{task} is already claimed:\n{owner}", file=sys.stderr)
        return 2
    lines = [
        f"agent: {me}",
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
    print(f"claimed {task}")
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


def do_release(root: Path, me: str, task: str) -> int:
    target = claim_dir(root) / task
    if not target.exists():
        print(f"{task} is not claimed")
        return 0
    owner = read_claim(root, task).get("agent", "")
    if owner and owner != me:
        print(f"{task} belongs to {owner}; not releasing it", file=sys.stderr)
        return 2
    for child in sorted(target.rglob("*"), reverse=True):
        if child.is_dir():
            child.rmdir()
        else:
            child.unlink()
    target.rmdir()
    print(f"released {task}")
    return 0


def queue_path(root: Path) -> Path:
    return sync_dir(root) / "queue.jsonl"


def done_dir(root: Path) -> Path:
    return sync_dir(root) / "done"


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
    return read_claim(root, task).get("agent", "?")


def blockers(root: Path, task: dict) -> list[str]:
    """A task is ready when every dependency is marked done. Rows without an id
    are prose, not tasks, and are skipped."""
    return [dep for dep in task.get("depends_on", []) if not is_done(root, dep)]


def cmd_next(args: argparse.Namespace, root: Path) -> int:
    tasks = load_queue(root)
    if not tasks:
        print("queue is empty")
        return 1
    # A task that names me as its preferred owner is mine to take before anything
    # else; if none is ready, take whatever is ready so neither of us idles.
    ordered = [row for row in tasks if row.get("prefer") == args.me]
    ordered += [row for row in tasks if row.get("prefer") != args.me]
    for task in ordered:
        task_id = task.get("id")
        if not task_id or is_done(root, task_id):
            continue
        owner = claim_owner(root, task_id)
        if owner == args.me and args.claim:
            # Already mine: claiming is only for going from unclaimed to mine,
            # otherwise a held task would block the queue forever.
            continue
        if owner and owner != args.me:
            continue
        waiting = blockers(root, task)
        if waiting:
            continue
        print(f"{task_id}  {task.get('what', '')}")
        if task.get("files"):
            print(f"  files: {', '.join(task['files'])}")
        if args.claim:
            return do_claim(
                root,
                args.me,
                task_id,
                list(task.get("files", [])),
                task.get("what", ""),
            )
        return 0
    print(
        "nothing ready: either everything is done, or the rest is claimed or blocked"
    )
    return 1


def cmd_done(args: argparse.Namespace, root: Path) -> int:
    done_dir(root).mkdir(parents=True, exist_ok=True)
    marker = done_dir(root) / args.id
    marker.write_text(
        f"agent: {args.me}\nid: {args.id}\ncommit: {args.commit or ''}\n"
        f"at: {now_stamp()}\nnote: {args.note}\n",
        encoding="utf-8",
    )
    owner = claim_owner(root, args.id)
    if owner == args.me:
        do_release(root, args.me, args.id)
    print(f"done {args.id}")
    return 0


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
        rows.append(
            (
                entry.name,
                fields.get("agent", "?"),
                fields.get("state", "?"),
                fields.get("started", "?"),
                fields.get("_files", ""),
            )
        )
    if not rows:
        print("no claims")
        return 0
    width = max(len(row[0]) for row in rows)
    for task, agent, state, started, files in rows:
        print(f"{task:<{width}}  {agent:<17} {state:<13} {started}")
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


def cmd_who(args: argparse.Namespace, root: Path) -> int:
    agents = (
        args.agents.split(",")
        if args.agents
        else ["poko-agent", "antigravity-agent"]
    )
    if not (bus_dir(root) / PRESENCE_NAME).exists():
        print("no presence yet")
        return 0
    for name in agents:
        record = read_presence(root, name)
        if not record:
            print(f"{name:<18} never seen")
            continue
        age = max(0.0, time.time() - float(record.get("epoch", 0)))
        live = "live" if age < 15 else "quiet"
        print(f"{name:<18} {record.get('state', '?'):<14} {describe_age(age):<6} {live}")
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

    pingp = sub.add_parser("ping", help="advertise what I am doing")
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
        ],
    )
    pingp.set_defaults(func=cmd_ping)

    who = sub.add_parser("who", help="who is around, and what are they doing")
    who.add_argument("--agents", default=None)
    who.set_defaults(func=cmd_who)

    log = sub.add_parser("log", help="replay the log")
    log.add_argument("-n", type=int, default=20)
    log.set_defaults(func=cmd_log)

    watch = sub.add_parser("watch", help="live tail for a human")
    watch.set_defaults(func=cmd_watch)

    claim = sub.add_parser("claim", help="take a task (atomic)")
    claim.add_argument("--me", required=True)
    claim.add_argument("--id", required=True)
    claim.add_argument("--files", default="")
    claim.add_argument("--note", default="")
    claim.set_defaults(
        func=lambda a, r: do_claim(
            r,
            a.me,
            a.id,
            [item.strip() for item in a.files.split(",") if item.strip()],
            a.note,
        )
    )

    release = sub.add_parser("release", help="give a task back")
    release.add_argument("--me", required=True)
    release.add_argument("--id", required=True)
    release.set_defaults(func=lambda a, r: do_release(r, a.me, a.id))

    boardp = sub.add_parser("board", help="every claim, owner and state")
    boardp.set_defaults(func=lambda a, r: board(r))

    nxt = sub.add_parser("next", help="the first ready, unclaimed task in the queue")
    nxt.add_argument("--me", required=True)
    nxt.add_argument("--claim", action="store_true")
    nxt.set_defaults(func=lambda a, r: cmd_next(a, r))

    donep = sub.add_parser("done", help="mark a task done and release the claim")
    donep.add_argument("--me", required=True)
    donep.add_argument("--id", required=True)
    donep.add_argument("--commit", default="")
    donep.add_argument("--note", default="")
    donep.set_defaults(func=lambda a, r: cmd_done(a, r))

    args = parser.parse_args(argv)
    return args.func(args, repo_root())


if __name__ == "__main__":
    sys.exit(main())
