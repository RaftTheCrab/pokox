# ADR 0001: The Mute sandbox decision — operator-supplied rules only, on the host

Status: Accepted (OD-3, P4)
Date: 2026-12-20
Deciders: OD-3 work order (P4: content is real)

## Context

Mute is Poko's deterministic scripting language. What ships in the tree today
is a bounded subset: a 3-operand i32 register VM (no float ops, no heap, no
pointers, no strings) fed by a lowering pipeline that supports functions,
`if`, `host` bindings and `allow:` capability ceilings — not the full language.
The repo says so itself: `mute/include/poko/mute/program.hpp:15` — "This is not
the full Mute language or a security sandbox" — and
`server/publishing/include/poko/publishing/submission.hpp` repeats it where the
publish gate declines to run the 1,000-tick sandbox pass.

Three places execute Mute today:

- **The server host** (`pokox_host`): loads one rule file from a local
  `--rule` path at startup (`server/host/main.cpp`), fails closed on a rule
  that does not compile, and steps `fn tick(n: i32) -> i32` per session per
  tick through `HostRuleRunner`.
- **The client demo path**: compiles the built-in demo rule
  (`assets/rules/demo_arena_score.mute`) and runs it client-side.
- **Publishing**: re-runs determinism and capability-ceiling lint on
  submissions. It never executes them.

P4 registers real games in the control plane. A registered game's host needs
that game's rule, so the question "who may hand the host a rule, and what can
a rule do" stops being theoretical. This ADR is the written decision the
replan asks for (`docs/plan/full-replan.md`, P4: "a written decision on the
Mute sandbox").

## Decision

1. **The host executes operator-supplied Mute rules only.** The host's rule
   input is the operator's local `--rule` file, compiled fail-closed at
   startup. There is no network path that injects a rule into a running host,
   and none may be added under this decision.
2. **The client executes built-in/client rules.** Client-side Mute runs rules
   shipped with the client or configured locally — the demo-rule path. A
   client rule cannot touch server state; the host's authority replay does
   not depend on client scripting.
3. **Creator-submitted Mute is linted, never executed, until P5 ships the
   signed delivery path and the publish run-gate.** Publishing keeps its
   lint-only semantics (determinism analysis + capability-ceiling check). The
   1,000-tick pre-execution run named in `submission.hpp` stays unimplemented
   until the delivery path that would make it load-bearing exists.
4. **The host grant is `replicate | spawn`, capped by the rule's own
   `allow:` ceiling.** `HostRuleRunner` passes the compiler's per-function
   capability masks through to the VM and intersects them with the operator
   grant; a rule that declares capabilities the host does not grant — or
   unknown capability names — traps `capability_denied` at the first
   privileged hostcall instead of running. The inert `ui` bit is not granted
   on the host path (no host-side UI hostcall exists). A rule with no
   `allow:` declaration runs under the operator grant unchanged.

## What the VM resists — and what it does not

The VM's enforcement is real but bounded. Name the threat classes honestly:

**Resisted (enforced and tested):**

- **Unbounded compute**: instruction budget (1M cap per run, 100k/tick for
  host rules) traps `budget_exceeded`; call depth capped at 64; hostcall
  quota of 1,000/tick (`mute/tests/unit/limits_test.cpp`).
- **Unbounded memory**: fixed 256 i32 registers per frame, no heap, no
  pointers, bytecode capped at 65,536 instructions. Scripts reach the world
  only through generation-checked integer handles.
- **Capability escape**: every hostcall dispatch checks the def's required
  bits against the effective grant (per-function `allow:` mask ∧ operator
  grant, `vm_core.cpp` `call_host`); `capability_test.cpp` covers the gate,
  and the D5 runner tests cover the host path end to end.
- **Nondeterminism**: the VM has no float ops, no clocks, no entropy, no I/O;
  the only route out is `call_host` into registered defs, and the determinism
  lint rejects builtins without a declared capability.
- **Replay forgery**: non-serializable hostcalls are denied in replay mode.

**Not resisted (this is not a hardened security sandbox):**

- **A malicious hostcall handler**: the VM cannot see inside a handler; a
  handler that loops or leaks is outside the VM's reach. Today's six world
  handlers are pure queries and queued commands; the boundary is only as
  strong as the handlers registered on it.
- **Hostile bytecode**: the VM validates bytecode at construction, but the
  decode path is not hardened against adversarial wire input and no fuzz
  coverage exists on the host path. Accepting bytecode from the network is
  out of scope under this decision.
- **Timing and microarchitectural side channels**: integer determinism is not
  constant-time anything. No isolation from the host process: a rule runs
  with the host's privileges once a hostcall dispatches.
- **Resource exhaustion below the caps**: 100k instructions per tick is
  bounded, not cheap. Quotas are spec defaults, not capacity measurements.

The `program.hpp:15` disclaimer therefore stands verbatim: this is not a
security sandbox. The decision scopes what the VM *is* — a determinism and
resource-bounding layer sufficient for operator-supplied rules — and does not
upgrade the label.

## Operator ≠ creator is procedural

Nothing cryptographically binds the host's rule file to a reviewed
submission: no signature, no manifest, no delivery path connects what a
creator submitted to publishing with what an operator deploys via `--rule`.
The operator/creator boundary is a process agreement — the operator chooses
to deploy a rule that was linted — not an enforced one. The ADR records this
rather than pretending a boundary exists; closing it (signed rule files bound
to a reviewed submission) is P5 scope together with the run-gate.

## P5 conditions for revisiting

This decision holds until **all three** of these ship:

1. **Signed delivery path**: a rule reaches the host only as a signed
   artifact bound to the reviewed submission it came from (closing the
   procedural gap above).
2. **Publish run-gate**: the 1,000-tick pre-execution sandbox run is
   implemented in the publish path (`submission.hpp` names the gate).
3. **Capability enforcement re-audit**: the hostcall surface is re-audited
   before any def requiring a capability beyond `replicate | spawn` is
   registered on the host path (the first such def turns the D5 intersection
   from defense-in-depth into the only wall).

At that point creator-submitted Mute may be considered for host execution,
with a fresh threat model for the delivery path.

## Per-game rules (open, not solved here)

`HostConfig.rule_source` is one file per host process. How a shared host
binary picks the right rule per registered game — whether the registry should
carry a per-game rule reference — is a user decision deferred until the
Studio publish path exists. For P4 the operator points each host at its
game's rule file by hand.

> **Resolved 2026-12-20 (ADR 0002, P5):** the operator-mapped model stands —
> one rule file per host process, the registry records a rule hash as
> metadata only, nothing fetched is ever executed. See
> `0002-mute-per-game-rules-p5.md`.

## Enforcement and tests

- `HostRuleRunner::load` passes the emitter's per-function `allow:` ceilings
  through (`EmitResult::capabilities`, MUT-36 narrowing) and caps the
  operator grant by the module ceiling — no more discarding the compiled
  masks for a hardcoded `0x3FF`.
- `host_test.cpp` (`test_mute_rule_capability_ceiling`): a rule whose
  ceiling exceeds the grant traps `capability_denied` at the first
  privileged hostcall; a rule using only granted bits runs unchanged; a
  ceiling of only unknown names denies every hostcall (fail closed); a rule
  with no `allow:` runs under the operator grant.
- Existing suites stay untouched: the demo rule and the publishing lint-only
  tests are unaffected.
