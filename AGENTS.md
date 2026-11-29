# Working agreements

Two AI agents work this repository at the same time, each in its own IDE, on the
same folder and the same git working tree. They coordinate through
`.agent-sync/`.

Read these before your first edit in a session:

1. `.agent-sync/README.md` — the protocol (live bus, claims, build dirs, git rules).
2. `python tools/agentsync/bus.py who` — who is live, and doing what.
3. `python tools/agentsync/bus.py wait --me <your name> --timeout 5` — anything
   addressed to you, since your last read.

Talk on the bus, decide in files. The bus is the fast lane between partners:

```bash
python tools/agentsync/bus.py say  --me <you> --to <them> --kind ask|status|review-request|review|done "…"
python tools/agentsync/bus.py ping --me <you> --state implementing|reviewing|waiting|blocked|idle
python tools/agentsync/bus.py wait --me <you> --timeout 60      # blocks, exits 0 on a message
```

The hard rules, if you read nothing else:

- Claim before you edit: `bus.py claim --me <you> --id <TASK-ID> --files a,b` is
  atomic and is your lock. Never edit a file another claim lists.
- One claim per agent at a time, listing every file you will write.
- The claim owner implements, the other reviews. Nobody edits what they review.
- Your own build directory. `poko-agent` uses `.tmp-build/nmake`,
  `antigravity-agent` uses `.tmp-build/nmake-g`. Never build in the same one.
- Stage explicit paths (`git commit -- path`). Never `git add -A`,
  `git commit -a`, `git stash`, `git checkout -- .`, `git reset` or `git clean`.
- Never edit `docs/plan/02-work-queue.md` to record status. Claims are status.
- Say hello when you start, say what you are on every few minutes of work, and
  say bye when you stop. A silent partner is treated as gone after 120 s.
- Write a `.agent-sync/messages/` file only for decisions that must survive a
  merge; everything else goes on the bus.

`.agent-sync/` is shared state and is tracked by git — do not add it to
`.gitignore` and do not delete another agent's claim unless the README's
dead-claim rule applies.
