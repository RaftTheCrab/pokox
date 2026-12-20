# ADR 0002: Per-game Mute rules and the moderation loop in P5 (amends ADR 0001)

Status: Accepted (amends ADR 0001)
Date: 2026-12-20
Deciders: OD-4 work order (P5), owner decision 2026-12-20

## Decision

Creator-submitted Mute stays **lint-only through P5**: a published scene is
inert data — canonical-CBOR `.pkx` plus mesh PMES chunks — rendered on the
existing Vulkan path, and no creator-authored code executes anywhere in the
delivery path. Per-game rules remain **operator-mapped** (ADR 0001's option
(a)): one rule file per host process, chosen by the operator's local
`--rule` mapping; the registry may record a rule **hash as metadata only**,
and nothing fetched from the registry is ever executed. ADR 0001's three
revisit conditions stand unchanged — the signed delivery path is now
partially real (the release-record signature over `word_key + manifest_cid`,
D3), but the 1,000-tick run-gate and the capability re-audit are not
delivered, so creator execution still requires a new decision.

**Pin (G13, written down rather than silent):** P5 moderation runs
single-operator — the takedown route is service-token-only and the two-
moderator vote is deferred, not forgotten; the route structurally permits a
second vote later (the moderator-keys table from migration 0004 exists and
is tested), and any P5 PR that makes a registry-sourced rule executable, or
removes content without an append-only audit row, violates this decision.

## Enforcement and tests

- The takedown write route (`POST /v1/games/:word/takedown`,
  `backend/workers/control/src/server.ts`) writes the terminal `takedowns`
  row and its `release_audit` append in one transaction, refusing free-text
  reasons with the machine vocabulary of `takedown_gate.py`.
- Publish quarantine (`review-routing.ts` + the publish route) keeps
  tiered submissions out of the catalog; scenes ship as data only.
- The report endpoint and ops read path carry no moderator-identity fields
  (the routes-contract `toEqual` pin keeps that guarantee).
