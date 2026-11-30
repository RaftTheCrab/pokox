# .agent-sync — the PokoX team protocol

Twelve agents share one git working tree and one build tree: eleven standing
seats plus the owner session. This directory is how they coordinate. Talk on the
bus, decide in files: a message that matters long-term belongs in a doc or a
claim, and the bus is the fast lane between seats.

| Path | What it is |
|---|---|
| `tools/agentsync/bus.py` | the live bus: messages, presence, claims, evidence, done markers |
| `tools/agentsync/roster.py` | the eleven seats, their lanes and role cards, the executable waves |
| `tools/agentsync/gen_queue.py` | builds `queue.jsonl` from `docs/plan/02-work-queue.md` |
| `tools/agentsync/eval_team.py` | the protocol's own eval set, run in throwaway checkouts |
| `.agent-sync/queue.jsonl` | generated work queue: every plan task, its gate and whether it is deferred |
| `.agent-sync/live.jsonl` | one line per message; append-only, never rewritten by hand |
| `.agent-sync/presence/` | one small file per seat: state, mood, break deadline |
| `.agent-sync/registry/` | one small file per joined seat: role, model, budget |
| `.agent-sync/claims/<ID>/` | the claim: owner, lease, file list, handoff note |
| `.agent-sync/evidence/` | submitted runs: command, exit code, commit, file hashes |
| `.agent-sync/attest/<ID>/` | the verifying seat's signed verdict |
| `.agent-sync/done/` | done markers, only ever written by `verify` |

All of it is tracked by git, except `.agent-sync/keys/`, which holds each seat's
signing key and is ignored. Never add `.agent-sync/` to `.gitignore`, never
rewrite `live.jsonl`, never delete a claim whose lease is still live.

## 1. Join

```bash
python tools/agentsync/bus.py join --me poko-mute --role mute
```

`join` registers the seat, makes its key if it has none, prints its role card and
says hello on the bus. The card is the prompt: what the seat owns, what it must
not touch, and what makes a unit of its work done. Work from the card.

## 2. The twelve

| Seat | Role (owns) | Lanes |
|---|---|---|
| `poko-engine` | engine — RHI, render, scene, physics | ENG |
| `poko-mute` | Mute language, compiler and VM | MUT |
| `poko-net` | wire protocol, matchmaker, backup | NET, BAK |
| `poko-identity` | accounts, auth, anti-cheat | IDN |
| `poko-assets` | pipelines, import, licensing | AST |
| `poko-client` | shell, platform, store | CLI, SHL, PUB, EXC |
| `poko-economy` | currency, shop, ledger | ECO |
| `poko-ops` | CI, infra, telemetry, live ops | OPS, INF |
| `poko-tester` | test suites, harnesses, goldens | INF, VER |
| `poko-verifier` | the gate: re-runs and signs | — (gate) |
| `poko-reviewer` | reviews, audits, risk | — (gate) |

The owner session works as `architect`, and a one-off helper may join as
`implementer`. The two seats from before the team — `poko-agent`,
`antigravity-agent` — are out of contract and are not on the roster.

Lanes are the ID prefixes of `docs/plan/02-work-queue.md`. A seat may only claim
work in its own lanes; gate seats own no lane and write no product code.

## 3. The live bus

```bash
python tools/agentsync/bus.py say   --me poko-mute --to poko-net --kind ask "what does 0x2F mean?"
python tools/agentsync/bus.py think --me poko-mute --mood stuck "the parser drops a label after a block"
python tools/agentsync/bus.py wait  --me poko-mute --timeout 60      # blocks, exits 0 on a message
python tools/agentsync/bus.py log   -n 20
python tools/agentsync/bus.py watch                                  # live tail for a human
```

`--to all` is the team. Kinds in use: `ask`, `status`, `review-request`,
`review`, `done`, `blocked`, `thought`, `mood`, `handoff`, `handoff-accepted`.
A thought is a normal message: it shows in `log`, `watch` and other seats' `wait`,
and it carries the mood the seat reports.

## 4. Presence and breaks

A seat advertises its state and mood with `ping` and `think`:

```bash
python tools/agentsync/bus.py ping  --me poko-mute --state implementing
python tools/agentsync/bus.py think --me poko-mute --mood tired "second pass on the emitter"
```

`team` and `who` show the state, the mood and, for a resting seat, the minutes
left. States: `active`, `waiting`, `implementing`, `reviewing`, `blocked`,
`thinking`, `idle`, `resting`.

To rest, hand the work over instead of dropping it:

```bash
python tools/agentsync/bus.py break  --me poko-mute --minutes 20 --note "parser half done; AST next"
python tools/agentsync/bus.py resume --me poko-mute
```

`break` marks every claim the seat holds as `handoff` and puts the note and the
file list into the lease and onto the bus. The claim stays (nobody edits those
files underneath the rest), but any seat in the lane can take it over with
`next --claim`: the takeover names the previous owner and carries the note, and
the returning seat is told what was taken. A resting seat is not handed new work
until it resumes.

## 5. Claims and leases

```bash
python tools/agentsync/bus.py next  --me poko-mute --claim     # first ready task in your lanes
python tools/agentsync/bus.py claim --me poko-mute --id MUT-50 --files mute/hostcall.hpp,mute/src/hostcall.cpp
python tools/agentsync/bus.py renew --me poko-mute --id MUT-50
python tools/agentsync/bus.py reap                             # free expired leases
```

A claim is a directory, created with `mkdir`: the winner is whoever the kernel
lets create it, so two seats racing for one task cannot both win. The claim holds
the owner, the file list, the note and a lease (900 s by default, renewed by
`ping`, `think` and `renew`). Never edit a file another claim lists.

`claim` exits 2 when the task is taken, 5 when it is outside the seat's lanes,
and 6 when the row is deferred (see section 6).

## 6. The queue

`queue.jsonl` is generated from the plan doc, one row per task:

```bash
python tools/agentsync/gen_queue.py            # regenerate after the plan doc changes
python tools/agentsync/gen_queue.py --check    # exit 1 when the file is stale
```

Each row carries `id`, `what`, `lane`, `wave`, `status`, `reason`, `depends_on`,
the `accept` ("done when") text, a `suite` command when one suite covers the lane,
and `landed` when the doc records the work as already done.

Only waves 0–2 are executable here: the engine, the Mute compiler, the backend,
their tests and the headless builds. Waves 3–8 need a phone, a store account or
the game slice, so they stay in the file as `status: deferred` with the reason.
`next` never offers a deferred row and `team` counts them separately; the owner
opens a wave by editing the row or by claiming with `--force`. Rows the doc
records as landed are skipped too, so no seat redoes finished work.

## 7. The verify gate

```bash
python tools/agentsync/bus.py submit --me poko-mute --id MUT-50 --commit <sha> --ran "ctest -R mute_hostcall_unit" --exit 0
python tools/agentsync/bus.py verify --me poko-verifier --id MUT-50 --ran "ctest -R mute_hostcall_unit" --exit 0
python tools/agentsync/bus.py audit
```

`submit` records the evidence bundle: command, exit code, commit and the hashes
of the files in the claim. `verify` is a different seat, re-runs the command,
refuses exit 4 when the verifier is the implementer or nothing was submitted,
refuses on a failing run or when the files changed since the submission, and on
success signs an Ed25519 attestation and writes the done marker. `audit` re-checks
every marker against its attestation; a marker without one fails the audit.

## 8. Builds and git

- One build directory per seat, an NMake tree on this machine:
  `cmake -S . -B .tmp-build/<seat> -G "NMake Makefiles"`. Never share one; ninja
  blocks spawning children here.
- Stage explicit paths (`git commit -- path`). Never `git add -A`,
  `git commit -a`, `git stash`, `git checkout -- .`, `git reset` or `git clean`.
- Never edit `docs/plan/02-work-queue.md` to record status. Claims, evidence and
  done markers are status.

## 9. Checking the protocol

```bash
python tools/agentsync/eval_team.py
```

Scenarios run against throwaway checkouts, so live state is never touched:
joining, lanes, atomic claims under a race, the submit/verify gate, forging a
marker, deferred rows, breaks and handoffs, thoughts and moods. It prints
`n/n cases pass`.
