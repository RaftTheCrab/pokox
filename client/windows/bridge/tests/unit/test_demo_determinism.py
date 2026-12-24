#!/usr/bin/env python3
"""G2-RERUN pinned trace: the client demo loop's 10,000-tick trace must be
byte-identical across processes.

The probe prints the client startup line, the rule header, one line per tick and
the final score; nothing in it reads the clock or the environment, so a second
process must reproduce the first exactly. The expected SHA-256 is recorded from
the verified two-run comparison in artifacts/g2-rerun and pins the simulation
against silent drift (a changed rule, hostcall order or projection all move it).
LF normalization only removes console newline differences.
"""
import hashlib
import pathlib
import subprocess
import sys

EXPECTED_SHA256 = 'f2aca3db02ea4f19d15dc01d2ba5ca6c048ccec499583688d520995bfbf08269'
TICKS = 10_000
root = pathlib.Path(__file__).resolve().parents[5]
scene = root / 'assets/scenes/arena_demo.pkx'
rule = root / 'assets/rules/demo_arena_score.mute'
probe = sys.argv[1]


def run(tag):
    result = subprocess.run(
        [probe, '--scene', str(scene), '--rule', str(rule), '--ticks', str(TICKS)],
        capture_output=True)
    if result.returncode != 0:
        raise SystemExit(f'{tag} exited {result.returncode}: {result.stderr!r}')
    return result.stdout.replace(b'\r\n', b'\n')


first = run('first run')
second = run('second run')
if first != second:
    raise SystemExit('two runs of the same demo probe differ')

lines = first.split(b'\n')
if len(lines) != TICKS + 4 or lines[-1] != b'':
    raise SystemExit(f'expected {TICKS} tick lines plus header and score, got {len(lines) - 1}')
if not lines[0].startswith(b'scene entities 4'):
    raise SystemExit(f'client startup did not load the arena scene: {lines[0]!r}')
if not lines[1].startswith(b'rule demo_arena_score ticks '):
    raise SystemExit(f'unexpected rule header: {lines[1]!r}')
if not lines[-2].startswith(b'final score '):
    raise SystemExit(f'missing final score line: {lines[-2]!r}')
score = int(lines[-2].split()[-1])
if score <= 0:
    raise SystemExit(f'the rule never scored: {score}')

digest = hashlib.sha256(first).hexdigest()
if EXPECTED_SHA256 != 'TBD' and digest != EXPECTED_SHA256:
    raise SystemExit(
        f'G2 demo trace mismatch: sha256 {digest} != {EXPECTED_SHA256}\n'
        f'first tick: {lines[2]!r}\nlast tick: {lines[-3]!r}')
print(f'G2 demo trace verified: {digest} score {score} two runs identical')
