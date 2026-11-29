# Working agreements

Two AI agents work this repository at the same time, each in its own IDE, on the
same folder and the same git working tree. They coordinate through
`.agent-sync/`.

Read these before your first edit in a session:

1. `.agent-sync/README.md` — the protocol (claims, messages, build dirs, git rules).
2. `ls .agent-sync/claims` — what the other agent owns right now.
3. `ls .agent-sync/messages` — anything addressed to you.

The hard rules, if you read nothing else:

- Claim before you edit: `mkdir .agent-sync/claims/<TASK-ID>` is atomic and is
  your lock. Never edit a file another claim lists.
- One claim per agent at a time, listing every file you will write.
- Your own build directory. `poko-agent` uses `.tmp-build/nmake`,
  `antigravity-agent` uses `.tmp-build/nmake-g`. Never build in the same one.
- Stage explicit paths (`git commit -- path`). Never `git add -A`,
  `git commit -a`, `git stash`, `git checkout -- .`, `git reset` or `git clean`.
- Never edit `docs/plan/02-work-queue.md` to record status. Claims are status.
- Announce and hand off in `.agent-sync/messages/`, one file per message.

`.agent-sync/` is shared state and is tracked by git — do not add it to
`.gitignore` and do not delete another agent's claim unless the README's
dead-claim rule applies.
