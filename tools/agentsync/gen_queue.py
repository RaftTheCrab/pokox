#!/usr/bin/env python3
"""Turn docs/plan/02-work-queue.md into .agent-sync/queue.jsonl.

One row per plan task, with its wave, its lane prefix, its dependencies, the
"done when" gate and whether this team can actually finish it here. Waves 0-2
(the engine, the Mute compiler, the backend and their tests) are offered as work;
everything that needs a phone, a store account or the game slice stays in the
file as `deferred` with the reason, so `bus.py next` never hands a seat a task it
cannot run and `bus.py team` can still count it.

    python tools/agentsync/gen_queue.py            # rewrite the queue
    python tools/agentsync/gen_queue.py --check    # exit 1 when it is stale

Stdlib only; the plan doc is the source of truth, this file is a build product.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from roster import EXECUTABLE_WAVES, wave_reason  # noqa: E402

PLAN_DOC = Path("docs/plan/02-work-queue.md")
QUEUE_FILE = Path(".agent-sync/queue.jsonl")

WAVE_RE = re.compile(r"^##\s+Wave\s+(\d+)")
ID_RE = re.compile(r"^[A-Z][A-Z0-9]*-\d+$")
RANGE_RE = re.compile(r"^([A-Z][A-Z0-9]*)-(\d+)\s*[–-]\s*(\d+)$")

# Sections whose table does not sit under a `## Wave N` heading. The engine
# completion rows are headless engine work that slots into wave 2; the Mute v1
# rows are the language the game needs, planned for the later waves.
SECTION_WAVES = (
    ("engine completion", 2),
    ("mute v1 completion", 5),
)

# Work inside the executable waves that still cannot be finished at a keyboard.
DEVICE_HINTS = (
    "physical android",
    "device matrix",
    "on a device",
    "on-device",
    "android device",
    "play store",
    "real phone",
    "two devices",
)

# The command the verifier re-runs for a lane, when one suite covers it. It is a
# hint: the seat records the command it actually ran in `submit --ran`.
LANE_SUITES = {
    "ENG": "ctest --test-dir .tmp-build/nmake",
    "MUT": "ctest --test-dir .tmp-build/nmake",
    "PER": "ctest --test-dir .tmp-build/nmake",
}


def split_row(line: str) -> list[str]:
    """Split a markdown table row on the pipes that are not inside backticks."""
    cells, current, ticked = [], [], False
    for char in line.strip().strip("|"):
        if char == "`":
            ticked = not ticked
            current.append(char)
        elif char == "|" and not ticked:
            cells.append("".join(current).strip())
            current = []
        else:
            current.append(char)
    cells.append("".join(current).strip())
    return cells


def parse_deps(cell: str) -> list[str]:
    deps: list[str] = []
    for token in re.split(r"[,;]\s*", cell):
        token = token.strip().strip("`*").strip()
        if not token or token in {"—", "-", "–", "none"}:
            continue
        ranged = RANGE_RE.match(token)
        if ranged:
            prefix, start, end = ranged.group(1), int(ranged.group(2)), int(ranged.group(3))
            width = len(ranged.group(2))
            deps.extend(f"{prefix}-{number:0{width}d}" for number in range(start, end + 1))
            continue
        if ID_RE.match(token):
            deps.append(token)
    return deps


def clean(text: str) -> str:
    text = text.replace("**", "").replace("`", "")
    text = re.sub(r"\s+", " ", text)
    return text.strip()


PROGRESS_RE = re.compile(
    r"^\s*[-*]?\s*([A-Z][A-Z0-9]*-\d+)\b[^\n]{0,140}?"
    r"\b(landed|added|exists|exist|delivered|implemented|shipped|verified)\b",
    re.IGNORECASE | re.MULTILINE,
)

# A verb right behind one of these is not a claim of progress: "not implemented
# or verified" and "never shipped" are notes that the piece is still open.
NEGATION_RE = re.compile(r"\b(?:not|never|no|neither|nor|none)\s*$", re.IGNORECASE)


def _claimed(match: re.Match[str]) -> bool:
    verb = match.start(2)
    return NEGATION_RE.search(match.string[max(0, verb - 12) : verb]) is None


def landed_ids(doc: str) -> set[str]:
    """Ids the doc records as implemented: `**ENG-60 landed, ...**` and the
    scaffold-progress notes that open with an id and say the piece `exists`, was
    `added`, `delivered`, `implemented`, `shipped` or `verified`. A verb behind a
    negation ("not implemented or verified") claims nothing, so that row stays
    open. Those rows are not work any more and their dependents may move on. A
    done marker is still what closes a task on the bus, so this is a hint, not a
    gate."""
    plain = doc.replace("**", "")
    ids = set(re.findall(r"^([A-Z][A-Z0-9]*-\d+)\s+landed", plain, re.IGNORECASE | re.MULTILINE))
    ids.update(match.group(1) for match in PROGRESS_RE.finditer(plain) if _claimed(match))
    return ids


def device_reason(what: str) -> str:
    lowered = what.lower()
    for hint in DEVICE_HINTS:
        if hint in lowered:
            return f"needs hardware ({hint}); not runnable by a seat at a keyboard"
    return ""


def build_rows(doc: str) -> list[dict]:
    landed = landed_ids(doc)
    rows: list[dict] = []
    wave = 0
    section = "wave 0"
    section_wave: int | None = None
    for raw in doc.splitlines():
        heading = re.match(r"^#{2,3}\s+(.+?)\s*$", raw)
        if heading:
            text = heading.group(1)
            section = text
            section_wave = None
            wave_match = WAVE_RE.match(raw)
            if wave_match:
                wave = int(wave_match.group(1))
            else:
                lowered = text.lower()
                for key, fixed in SECTION_WAVES:
                    if key in lowered:
                        section_wave = fixed
                        break
            continue
        if not raw.lstrip().startswith("|"):
            continue
        cells = split_row(raw)
        if len(cells) < 4:
            continue
        ident = clean(cells[0])
        if ID_RE.match(cells[0].strip("* ")) is None and ident.upper() != "GATE":
            continue
        this_wave = section_wave if section_wave is not None else wave
        what = clean(cells[1])
        depends = parse_deps(cells[2])
        accept = clean(cells[-1])
        if ident.upper() == "GATE":
            gate_ids = [token.strip("* ") for token in re.split(r"[,;]\s*", cells[1]) if token.strip()]
            row = {
                "id": f"GATE-W{this_wave}",
                "kind": "gate",
                "what": f"wave {this_wave} gate {', '.join(clean(g) for g in gate_ids)}: {accept}",
                "lane": "GATE",
                "depends_on": depends,
                "accept": accept,
                "wave": this_wave,
                "gated": True,
                "suite": "",
            }
            rows.append(row)
            continue
        row = {
            "id": ident,
            "what": what,
            "lane": ident.split("-")[0],
            "depends_on": depends,
            "accept": accept,
            "wave": this_wave,
            "gated": True,
            "suite": LANE_SUITES.get(ident.split("-")[0], ""),
            "source": section,
        }
        rows.append(row)
    for row in rows:
        staged = device_reason(row["what"]) if row["wave"] in EXECUTABLE_WAVES else ""
        if row["wave"] not in EXECUTABLE_WAVES:
            row["status"] = "deferred"
            row["reason"] = wave_reason(int(row["wave"]))
        elif staged:
            row["status"] = "deferred"
            row["reason"] = staged
        else:
            row["status"] = "ready"
            row["reason"] = ""
        if row["id"] in landed:
            row["landed"] = True
    return rows


def render(rows: list[dict]) -> str:
    lines = [
        "# generated by tools/agentsync/gen_queue.py from docs/plan/02-work-queue.md",
        "# do not edit by hand: regenerate, then claim work through bus.py",
    ]
    for row in rows:
        ordered = {
            key: row[key]
            for key in (
                "id",
                "what",
                "lane",
                "wave",
                "status",
                "reason",
                "depends_on",
                "accept",
                "suite",
                "gated",
                "landed",
                "kind",
                "source",
            )
            if key in row
        }
        lines.append(json.dumps(ordered, separators=(",", ":")))
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="build the agent work queue from the plan doc")
    parser.add_argument("--plan", default=str(PLAN_DOC))
    parser.add_argument("--out", default=str(QUEUE_FILE))
    parser.add_argument("--check", action="store_true", help="exit 1 if the queue is stale")
    args = parser.parse_args(argv)

    plan = Path(args.plan)
    if not plan.exists():
        print(f"{plan} not found; run this from the repository root", file=sys.stderr)
        return 1
    rows = build_rows(plan.read_text(encoding="utf-8"))
    text = render(rows)
    out = Path(args.out)
    if args.check:
        if out.exists() and out.read_text(encoding="utf-8") == text:
            print(f"queue up to date: {len(rows)} rows")
            return 0
        print(f"queue is stale: regenerate with `python {Path(__file__).as_posix()}`", file=sys.stderr)
        return 1
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8", newline="\n")
    ready = [row for row in rows if row["status"] == "ready"]
    deferred = [row for row in rows if row["status"] == "deferred"]
    waves: dict[int, int] = {}
    for row in ready:
        waves[row["wave"]] = waves.get(row["wave"], 0) + 1
    wave_text = ", ".join(f"wave {wave}: {count}" for wave, count in sorted(waves.items()))
    print(f"{len(rows)} rows -> {out.as_posix()}")
    print(f"  ready {len(ready)} ({wave_text})")
    print(f"  deferred {len(deferred)} (needs a device, a store account or a later wave)")
    print(f"  already landed per the doc: {sum(1 for row in rows if row.get('landed'))}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
