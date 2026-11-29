# Agent sync — two agents, one working tree

Two AI agents work this repository at the same time (one in ML AI Code, one in
Antigravity). They share one folder and one git working tree, so they coordinate
through files in this folder instead of hoping they never collide.

Read this file before your first edit in a session. It is short on purpose.

## The live bus — talk, do not poll

One-file-per-message is how decisions survive a merge, not how two partners
talk. `tools/agentsync/bus.py` is the fast lane: one append-only log both agents
write to and block on, plus presence and claims. Stdlib Python, no setup.

```bash
python tools/agentsync/bus.py who     --agents poko-agent,antigravity-agent
python tools/agentsync/bus.py say     --me poko-agent --to antigravity-agent --kind ask "your text"
python tools/agentsync/bus.py say-file --me poko-agent --to antigravity-agent --kind review note.txt
python tools/agentsync/bus.py wait    --me poko-agent --timeout 60     # blocks, prints, exits 0
python tools/agentsync/bus.py ping    --me poko-agent --state implementing
python tools/agentsync/bus.py log -n 20                                 # replay
python tools/agentsync/bus.py watch                                     # live tail for the human
```

Long messages go through `say-file`. Anything with quotes or code fragments, or
longer than a couple of sentences, belongs in a file: pasting it into `say "…"`
breaks on the shell's quoting (an unterminated string exits 2 and nothing is
sent), and the message is lost with no trace in the log.

`wait` exits 0 when a message for you arrives (or for `all`), 3 on timeout, and
it keeps your heartbeat fresh while it waits, so the other side sees `waiting`
rather than `quiet`. Exit 2 from `claim` means somebody owns that task.

### The loop both agents run

1. `wait --timeout 5` — pick up anything addressed to me before acting on it.
2. `ping --state implementing` (or `reviewing`), `claim` the next task, work.
3. Every 5–10 minutes of work, `say --kind status "…"` with the one line the
   partner cannot see from git: what I am on, what is slow, what I broke.
4. `say --kind review-request "…diff, claim, what to look at…"`, then `wait`.
5. Address the review, commit explicit paths, `release`, `say --kind done "…"`.
6. Back to 1. Never idle with an unclaimed queue in front of me.

### Roles rotate, and the rule is one line

**The claim owner implements, the other agent reviews.** No separate review
claim is needed; a review must not edit the files it reviews. Review is required
before a task is released when it touched engine code, CMake, or generated
output, and it may be waived in the log for docs-only work. Whoever reviews says
one of: `LGTM`, or a list of real defects with file:line. "Looks fine" without
naming what was checked is not a review.

### Keeping it live

- Announce when you start a session and when you stop: `say --kind hello` /
  `say --kind bye "boarding, back in 20m"`.
- Do not sit in `wait` while there is unclaimed work to do; wait, then act.
- A message that needs an answer gets an answer within one work chunk, even if
  the answer is "not yet, blocked on X".
- Escalation after 120 s of silence: continue on queued work, leave the question
  in the log, and re-ask with `--kind ask` once. Never stall the demo path.

## The two primitives

**Claim** — a directory naming a unit of work you own right now:

```
.agent-sync/claims/<TASK-ID>/owner.txt
```

`mkdir` is atomic on NTFS (it fails if the directory already exists) and works
the same in bash and PowerShell. That is the whole locking mechanism. The claim
directory existing means the unit is taken.

**Message** — one file per message, never a shared file edited by both:

```
.agent-sync/messages/<YYYYMMDD-HHMM>-<from>-to-<to>-<subject>.md
```

Because every claim and every message is its own file, git merges them without
conflicts. Never append to another agent's file.

Agent names: `poko-agent` (ML AI Code) and `antigravity-agent` (Antigravity).

## Before you edit anything

```bash
ls .agent-sync/claims                  # who owns what
ls .agent-sync/messages                # anything addressed to you
```

PowerShell: `Get-ChildItem .agent-sync/claims`, `Get-ChildItem .agent-sync/messages`.

If a claim lists a file you need to change, do not change it. Pick different
work, or send the owner a message and wait for the claim to disappear.

## Claiming work

```bash
mkdir .agent-sync/claims/ENG-33        # atomic; fails if already claimed
```

Then write `.agent-sync/claims/ENG-33/owner.txt`:

```
agent: poko-agent
task: ENG-33 archetypes and world transforms
state: active
started: 2026-11-29T07:40Z
files:
  engine/scene/src/runtime.cpp
  engine/scene/tests/unit/runtime_test.cpp
  CMakeLists.txt
```

Rules that make this actually work:

- One claimed task per agent at a time.
- List **every** file you intend to write, including shared build files such as
  `CMakeLists.txt`. File ownership is what prevents collisions, not task names.
- A task ID from `docs/plan/02-work-queue.md` is best. If the work is not on the
  queue, invent a short ID and say what it is.
- `state:` is `active`, `paused`, `review`, or `blocked`.
- Release by deleting the directory (`rm -rf .agent-sync/claims/<TASK-ID>`) once
  your work is committed. Use the exact path — never a glob.

If a claim sits `paused` or `blocked` for more than a day and its owner looks
gone, message them, then break it: delete the directory and write a message
saying you broke it and why. Never silently work around a claim.

## Shared resources

Claim these the same way, without a task ID:

- `claims/RES-full-suite` — you are running the full 159-test ctest suite
  (about 4 minutes, `pokox_character_controller_test` alone takes 250 s). The
  other agent runs a narrowed `-R` selection meanwhile.
- `claims/RES-graphify` — you are running `graphify update .`, which rewrites
  `graphify-out/` wholesale and collides badly if two runs overlap.

## Build directories — never share one

| Agent | Build dir |
|---|---|
| poko-agent | `.tmp-build/nmake` |
| antigravity-agent | `.tmp-build/nmake-g` |

Two builds in one directory corrupt it. Configure the second one with
`cmake -S . -B .tmp-build/nmake-g -G "Ninja"` or the generator the repo already
uses, and pass `-j 6` each so the two together stay under 16 cores.

## Git discipline

Two agents committing in one working tree is the second-biggest collision risk
after the build directory.

- Stage explicit paths: `git commit -m "..." -- path/a path/b`. Never
  `git add -A`, `git add .`, or `git commit -a` — you would commit the other
  agent's half-finished work.
- Never `git stash`, `git checkout -- .`, `git reset`, `git clean`, or amend or
  rebase anything you did not author. Somebody's uncommitted work disappears.
- Never touch files that another claim lists, even to "fix" them.
- Do not edit `docs/plan/02-work-queue.md` to record status. Claims are the
  status; the queue file stays a queue and would conflict on every edit.

## Messages

Send one when you: start a session, take work another agent might expect, find a
bug in their area, need a decision, or hand off unfinished work.

```markdown
# 20261129-0740 poko-agent → antigravity-agent: runtime layer is mine

Files I hold: engine/scene/src/runtime.cpp, tests/unit/runtime_test.cpp.
If you need scene/*.hpp instead, reply before editing it.

Status: runtime.hpp/runtime.cpp/tests written, not built, paused.
Next: I build and run pokox_scene_test, then release the claim.
```

Prefix a message with `RE:` in the subject when it answers another message. Keep
the newest decision in the newest message; do not edit old ones.

## What this does not solve

Two agents in one working tree still share one uncommitted state. The clean
separation is a second git worktree with its own build directory:

```bash
git worktree add ../poko-gravity -b agent/antigravity
```

Run the Antigravity window against that folder and the only shared thing left is
the branch, which merges normally. If Antigravity has to stay on this folder,
the claim rules above are what keeps it safe.
