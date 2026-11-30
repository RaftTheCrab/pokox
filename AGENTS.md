# Working agreements

Twelve AI agents share this repository: eleven standing seats plus the owner
session, one git working tree, one build tree, each in its own IDE or session.
They coordinate through `.agent-sync/`. The roster, its lanes and each seat's
role card live in `tools/agentsync/roster.py`. The two seats from before the team
(`poko-agent`, `antigravity-agent`) are out of contract and gone.

Read these before your first edit in a session:

1. `.agent-sync/README.md` — the protocol (join, live bus, thoughts and breaks,
   claims and leases, the submit/verify gate, build dirs, git rules).
2. `python tools/agentsync/bus.py team` — every seat, its role, liveness, mood
   and current task.
3. `python tools/agentsync/bus.py wait --me <your name> --timeout 5` — anything
   addressed to you, since your last read.

Talk on the bus, decide in files. The bus is the fast lane between seats:

```bash
python tools/agentsync/bus.py join --me <you> --role architect|implementer|engine|mute|net|identity|assets|client|economy|ops|tester|verifier|reviewer
python tools/agentsync/bus.py say  --me <you> --to <them> --kind ask|status|review-request|review|done|blocked "…"
python tools/agentsync/bus.py think --me <you> --mood stuck|lost|focused|tired|excited "…"
python tools/agentsync/bus.py ping --me <you> --state implementing|reviewing|waiting|blocked|thinking|idle
python tools/agentsync/bus.py break --me <you> --minutes 20 --note "where I stopped, what is next"
python tools/agentsync/bus.py resume --me <you>
python tools/agentsync/bus.py wait --me <you> --timeout 60      # blocks, exits 0 on a message
```

`join` prints the role card: what that seat owns, what it must not touch, and
when a unit of its work is done. Work from the card, not from memory.

The hard rules, if you read nothing else:

- Claim before you edit: `bus.py next --me <you> --claim` (or `bus.py claim --me
  <you> --id <TASK-ID> --files a,b`) is atomic and is your lock. Never edit a file
  another claim lists.
- One claim per seat at a time, listing every file you will write. Claims carry
  a lease; `ping` renews it, `reap` frees a dead seat's task.
- Stay in your lanes. A seat may only take work whose id prefix is in its role
  card; gate seats (verifier, reviewer) never write product code.
- The claim owner implements; a different seat verifies. Nobody edits what they
  review, and nobody signs their own work: `bus.py verify` refuses the
  implementer with exit 4.
- A task is done when its acceptance command ran and passed, and evidence was
  submitted: `bus.py submit --ran "<cmd>" --exit 0` then `verify`. A `done`
  marker without an attestation fails `bus.py audit`.
- Never pick up a deferred task: the queue marks work that needs a phone, a
  store account or the game slice, and `claim` refuses it with exit 6. Only the
  owner opens those waves.
- Your own build directory, one per seat, never the same one twice. On this
  machine that is an NMake tree: `cmake -S . -B .tmp-build/<seat> -G "NMake
  Makefiles"`; ninja blocks spawning children here.
- Stage explicit paths (`git commit -- path`). Never `git add -A`,
  `git commit -a`, `git stash`, `git checkout -- .`, `git reset` or `git clean`.
- Never edit `docs/plan/02-work-queue.md` to record status. Claims, evidence and
  done markers are status.
- Say hello when you start, say what you are on every few minutes of work, share
  a thought when you are stuck, and say bye — or `break` with a handoff note, so
  the lane can carry on — when you stop. A silent seat's lease expires and its
  task is freed.

`.agent-sync/` is shared state and is tracked by git — do not add it to
`.gitignore`, do not rewrite `live.jsonl`, and do not delete another seat's
claim unless its lease has expired.
