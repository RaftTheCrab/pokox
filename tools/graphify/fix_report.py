"""Make graphify-out/graph.html self-contained.

graphify regenerates the report from a template baked into its binary: the page
pulls vis-network from unpkg, stabilizes for 200 iterations and keeps a fixed
280px sidebar. That breaks offline viewing and squeezes the canvas on narrow
screens. Re-run this after `graphify update .`; it is idempotent.
"""

from __future__ import annotations

import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REPORT = ROOT / "graphify-out" / "graph.html"
LIB = Path(__file__).resolve().parent / "vis-network.min.js"
INSTALLED_LIB = ROOT / "graphify-out" / "vis-network.min.js"

CDN_TAG = re.compile(r'<script src="https://unpkg\.com/vis-network[^>]*></script>')
LOCAL_TAG = '<script src="vis-network.min.js"></script>'
INLINE_MARKER = "<!-- vis-network inlined by tools/graphify/fix_report.py -->"
MEDIA_QUERY = """  @media (max-width: 700px) {
    body { flex-direction: column; }
    #graph { min-height: 0; }
    #sidebar { width: 100%; height: 45vh; border-left: none; border-top: 1px solid var(--border); }
  }
"""


def main() -> int:
    if not REPORT.exists():
        print(f"{REPORT.name}: no report to patch")
        return 0

    html = REPORT.read_text(encoding="utf-8")
    original = html
    changes: list[str] = []

    lib_js = LIB.read_text(encoding="utf-8")
    inline_tag = f"{INLINE_MARKER}\n<script>\n{lib_js}\n</script>"
    if INLINE_MARKER not in html:
        html, cdn = CDN_TAG.subn(lambda _m: inline_tag, html, count=1)
        if cdn:
            changes.append("inlined vis-network")
        else:
            html, local = re.subn(
                re.escape(LOCAL_TAG), lambda _m: inline_tag, html, count=1
            )
            if local:
                changes.append("inlined vis-network")

    html, iterations = re.subn(
        r"iterations: 200(?=[,\s}])", "iterations: 30", html, count=1
    )
    if iterations:
        changes.append("30 stabilization iterations")

    if "@media (max-width: 700px)" not in html:
        html, added = re.subn(
            r"(?m)^(  #sidebar \{.*\n)",
            lambda m: m.group(1) + MEDIA_QUERY,
            html,
            count=1,
        )
        if added:
            changes.append("narrow-screen layout")

    if html != original:
        REPORT.write_text(html, encoding="utf-8")

    if not INSTALLED_LIB.exists() or INSTALLED_LIB.stat().st_size != LIB.stat().st_size:
        shutil.copyfile(LIB, INSTALLED_LIB)
        changes.append("copied vis-network.min.js")

    print(f"{REPORT.name}: " + (", ".join(changes) if changes else "already current"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
