"""Dump large sources in line-aligned parts so edits can use exact anchors.

One-shot: the workflow that runs this deletes it in the same commit.
"""
from pathlib import Path

FILES = {
    "host_hpp": "server/host/include/poko/host/host.hpp",
    "slot_registry_hpp": "server/matchmaker/include/poko/matchmaker/slot_registry.hpp",
    "reconnect_hpp": "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    "hostcall_hpp": "mute/include/poko/mute/hostcall.hpp",
    "vm_core_cpp": "mute/src/vm/vm_core.cpp",
}
OUT = Path("docs/analysis/m-batch")
CHUNK = 8000


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    report = []
    for name, path in FILES.items():
        src = Path(path)
        if not src.exists():
            report.append(f"MISS {path}")
            continue
        text = src.read_text(encoding="utf-8")
        lines = text.splitlines(keepends=True)
        parts = []
        cur = ""
        for line in lines:
            if cur and len(cur) + len(line) > CHUNK:
                parts.append(cur)
                cur = ""
            cur += line
        if cur:
            parts.append(cur)
        for i, part in enumerate(parts, 1):
            (OUT / f"{name}.part{i}.txt").write_text(part, encoding="utf-8")
        report.append(
            f"OK {path} bytes={len(text.encode('utf-8'))} lines={len(lines)} parts={len(parts)}"
        )
    (OUT / "report.txt").write_text("\n".join(report) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
