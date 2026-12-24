#!/usr/bin/env python3
"""Capture the fixed two-mesh Vulkan scene on isolated X11 and compare a pixel hash.

Modeled on cube_golden.py, but the comparison is a SHA-256 of the raw RGB
pixels — NOT byte-exact PNG bytes — because llvmpipe output is only stable on
the same pinned software stack, not across PNG encoders or minor driver
updates. The fixture must be generated on the exact runner image CI pins; a
hash mismatch after an image change means regenerate the fixture in a reviewed
change, never fail closed on unknown pixels silently.

Run only on the documented pinned software-renderer configuration; this is not
a portable hardware image test.
"""
import argparse
import hashlib

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

import cube_golden  # shared X11 capture + canonical PNG encoder (same directory)

WIDTH, HEIGHT, FRAMES = cube_golden.WIDTH, cube_golden.HEIGHT, cube_golden.FRAMES
TITLE = b'PokoX - Vulkan scene'


def find_window(x11):
    import ctypes
    root, parent, count = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.c_uint()
    children = ctypes.POINTER(ctypes.c_ulong)()
    if not x11.x.XQueryTree(x11.display, x11.root, ctypes.byref(root), ctypes.byref(parent),
                            ctypes.byref(children), ctypes.byref(count)):
        raise RuntimeError('XQueryTree failed')
    found = []
    try:
        for index in range(count.value):
            name = ctypes.c_void_p()
            if x11.x.XFetchName(x11.display, children[index], ctypes.byref(name)) and name.value:
                try:
                    if ctypes.string_at(name) == TITLE:
                        found.append(children[index])
                finally:
                    x11.x.XFree(name)
    finally:
        if children:
            x11.x.XFree(children)
    if len(found) > 1:
        raise RuntimeError('multiple scene windows: use an isolated X display')
    return found[0] if found else None


def pixel_hash(rgb: bytes) -> str:
    return hashlib.sha256(rgb).hexdigest()


def run(exe, scene, mesh_dir, vertex, fragment, golden, capture, actual_output):
    x11 = cube_golden.X11()
    x11.find_window = lambda: find_window(x11)
    try:
        if x11.find_window() is not None:
            raise RuntimeError('pre-existing scene window: use an isolated X display')
        with tempfile.TemporaryDirectory(prefix='poko-scene-golden-') as temp:
            folder = Path(temp)
            config = folder / 'window.cbor'
            config.write_bytes(cube_golden.CONFIG)
            with (folder / 'scene.log').open('w+t', encoding='utf-8') as log:
                command = [str(exe), '--frames', str(FRAMES), '--config', str(config),
                           '--light', '0.4', '0.7', '0.6', '--golden-view',
                           '--scene', str(scene), '--mesh-dir', str(mesh_dir),
                           '--vertex', str(vertex), '--fragment', str(fragment)]
                process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT)
                try:
                    window = None
                    deadline = time.monotonic() + 30
                    while time.monotonic() < deadline and process.poll() is None:
                        window = x11.find_window()
                        if window:
                            break
                        time.sleep(0.05)
                    if not window:
                        raise RuntimeError('scene window not found')
                    previous = None
                    image = None
                    transient_failures = 0
                    while time.monotonic() < deadline and process.poll() is None:
                        try:
                            current = x11.capture(window)
                        except RuntimeError:
                            transient_failures += 1
                            if transient_failures > 40:
                                raise
                            time.sleep(0.15)
                            continue
                        transient_failures = 0
                        colors = {current[i:i + 3] for i in range(0, len(current), 3)}
                        if len(colors) >= 3 and current == previous:
                            image = current
                            break
                        previous = current
                        time.sleep(0.15)
                    if image is None:
                        raise RuntimeError('no stable, nonblank frame was presented')
                    code = process.wait(timeout=45)
                    log.seek(0)
                    output = log.read()
                    match = re.search(
                        r'POKO_SCENE_RESULT submitted=(\d+) entities=(\d+) uploads=(\d+) '
                        r'validation_requested=(\w+) graphics_errors=(\d+) graphics_warnings=(\d+)', output)
                    if code or not match or match.groups() != (str(FRAMES), '3', '2', 'true', '0', '0'):
                        raise RuntimeError(f'scene failed or reported graphics diagnostics (exit {code})')
                    if not re.search(r"Using physical device 'llvmpipe\b", output):
                        raise RuntimeError('expected llvmpipe software adapter not confirmed')
                    digest = pixel_hash(image)
                    if capture:
                        if capture.is_symlink():
                            raise RuntimeError('refusing to write a symlink output')
                        capture.write_text(digest + '\n', encoding='utf-8')
                        print(f'Captured pixel hash to {capture}: {digest}')
                        return 0
                    recorded = golden.read_text(encoding='utf-8').strip()
                    if digest != recorded:
                        print(f'PIXEL HASH MISMATCH: observed {digest}, fixture {golden} {recorded}')
                        if actual_output:
                            Path(actual_output).write_bytes(cube_golden.canonical_png(WIDTH, HEIGHT, image))
                            print(f'observed image written to {actual_output}')
                        return 1
                    print(f'PASS: software Vulkan pixel hash matches, {FRAMES} frames, '
                          '0 graphics errors/warnings')
                    return 0
                except Exception:
                    if process.poll() is None:
                        process.terminate()
                        try:
                            process.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            process.kill()
                            process.wait()
                    log.seek(0)
                    raise RuntimeError(f'scene run failed:\n{log.read()}')
    finally:
        x11.close()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--scene', type=Path, required=True)
    parser.add_argument('--mesh-dir', type=Path, required=True)
    parser.add_argument('--vertex', type=Path, required=True)
    parser.add_argument('--fragment', type=Path, required=True)
    parser.add_argument('--golden', type=Path, help='fixture pixel-hash file')
    parser.add_argument('--capture', type=Path, help='write the observed hash (fixture update)')
    parser.add_argument('--actual', type=Path, help='where to write the observed PNG on mismatch')
    args = parser.parse_args()
    if not args.capture and not args.golden:
        parser.error('either --golden or --capture is required')
    try:
        return run(args.exe, args.scene, args.mesh_dir, args.vertex, args.fragment,
                   args.golden, args.capture, args.actual)
    except RuntimeError as error:
        print(f'FAIL: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
