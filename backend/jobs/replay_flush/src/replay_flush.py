from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path

MAX_RING_TICKS = 64
RETENTION_SECONDS = 30 * 24 * 3600


@dataclass(frozen=True)
class ReplayTick:
    tick: int
    state_hash: str
    rejected: bool = False


def flush_ring(
    out_dir: Path,
    session_id: str,
    ticks: list[ReplayTick],
    now_epoch_s: int,
    case_evidence: bool = False,
) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    ring = ticks[-MAX_RING_TICKS:]
    payload = {
        "session_id": session_id,
        "flushed_at": now_epoch_s,
        "case_evidence": case_evidence,
        "ticks": [
            {"tick": t.tick, "state_hash": t.state_hash, "rejected": t.rejected}
            for t in ring
        ],
    }
    target = out_dir / f"{session_id}.replay.json"
    target.write_text(json.dumps(payload, separators=(",", ":")), encoding="utf-8")
    return target


def cleanup_expired_replays(out_dir: Path, now_epoch_s: int) -> list[Path]:
    removed: list[Path] = []
    if not out_dir.exists():
        return removed
    for path in sorted(out_dir.glob("*.replay.json")):
        data = json.loads(path.read_text(encoding="utf-8"))
        if data.get("case_evidence", False):
            continue
        age = now_epoch_s - int(data.get("flushed_at", 0))
        if age > RETENTION_SECONDS:
            path.unlink()
            removed.append(path)
    return removed
