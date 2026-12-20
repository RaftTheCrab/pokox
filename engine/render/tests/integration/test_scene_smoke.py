#!/usr/bin/env python3
"""P4 D4 smoke tier: run the scene render headless for N frames and assert a clean exit.

No pixel comparison (that is scene_golden.py). Requires a display with a
Vulkan-capable adapter — in CI, xvfb-run + mesa-vulkan-drivers (lavapipe).
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--scene', type=Path, required=True)
    parser.add_argument('--mesh-dir', type=Path, required=True)
    parser.add_argument('--vertex', type=Path, required=True)
    parser.add_argument('--fragment', type=Path, required=True)
    parser.add_argument('--frames', type=int, default=3)
    args = parser.parse_args()
    command = [str(args.exe), '--frames', str(args.frames),
               '--scene', str(args.scene), '--mesh-dir', str(args.mesh_dir),
               '--vertex', str(args.vertex), '--fragment', str(args.fragment)]
    result = subprocess.run(command, capture_output=True, text=True, timeout=120)
    if result.returncode != 0:
        print(f'FAIL: exit {result.returncode}\n{result.stdout}\n{result.stderr}', file=sys.stderr)
        return 1
    match = re.search(
        r'POKO_SCENE_RESULT submitted=(\d+) entities=(\d+) uploads=(\d+) '
        r'validation_requested=(\w+) graphics_errors=(\d+) graphics_warnings=(\d+)',
        result.stdout)
    if not match:
        print(f'FAIL: no POKO_SCENE_RESULT line\n{result.stdout}', file=sys.stderr)
        return 1
    submitted, entities, uploads, validation, errors, warnings = match.groups()
    if (int(submitted), entities, uploads, validation, errors, warnings) != \
            (args.frames, '3', '2', 'true', '0', '0'):
        print(f'FAIL: unexpected result line: {match.group(0)}', file=sys.stderr)
        return 1
    print(f'PASS: scene smoke, {submitted} frames, {uploads} meshes uploaded, '
          '0 graphics errors/warnings')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
