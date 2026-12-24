# PUB-09 — GitHub source mirror

Every published word is mirrored to a public GitHub repository, so the
sources of a released game stay retrievable without an account on our
infrastructure. The mirror is a release-per-publish log: nothing in the
repository's branch history changes, and nothing is ever rewritten except by
re-dispatching the same tag.

## Data flow

1. The submit flow (PUB-06) stores the game's source and signed manifest in
   the PUB-04 content store under their cids and records the release in the
   registry (PUB-05).
2. After the release goes live, the publish worker calls
   `plan_source_mirror()` (`server/publishing/include/poko/publishing/
   source_mirror.hpp`). The plan is pure: equal requests produce
   byte-identical plans, so a re-dispatch is a no-op.
3. The worker POSTs the plan's `dispatch_payload` to the mirror repository's
   `workflow_dispatch` event on `main` (GitHub API
   `POST /repos/{owner}/{repo}/actions/workflows/source-mirror.yml/dispatches`).
4. `workflow/source-mirror.yml` (this directory, the tracked template the
   mirror repository installs as `.github/workflows/source-mirror.yml`)
   downloads each object from R2 by cid, verifies it, and cuts the release.

## Release contents

For word `WobblyMango` (tag = percent-escaped word, ref-safe):

| Asset                     | Content                                  |
|---------------------------|------------------------------------------|
| `WobblyMango.source`      | the submitted source blob (cid `source_cid`) |
| `WobblyMango.manifest.cbor` | the signed manifest (cid `manifest_cid`) |
| `WobblyMango.manifest.sig` | detached registry signature, hex-decoded  |

The release title and notes come from the plan; the notes record the
position, word, cids and publish time, one field per line, deterministic.

## Verification the workflow performs

- The target repository guard refuses dispatches whose `owner/repo` input
  does not name the repository the workflow runs in.
- Each downloaded object's SHA-256 must equal its cid (cids are sha256 hex)
  and its byte length must equal the plan's `size`.
- `registry_sig` must be lowercase hex of even length before it is decoded
  with `xxd -r -p`.

## Secrets the mirror repository needs

- `R2_ACCOUNT_ID`, `R2_BUCKET`, `R2_ACCESS_KEY_ID`,
  `R2_SECRET_ACCESS_KEY` — read-only credentials for the bucket that backs
  the content store. Objects are addressed flat (`s3://$R2_BUCKET/$cid`),
  matching `r2_object_uri()` in `object_store.cpp`.

## Idempotency and teardown

An existing release is refreshed in place (`gh release upload --clobber` +
`gh release edit`), so re-running a dispatch for the same tag never
duplicates assets. Rollback (PUB-08) only hides the word server-side; taking
down an already-mirrored release is deliberate and manual
(`gh release delete`), and is not part of the automated pipeline.

## What the mirror never contains

No signing keys, no registry state, no client telemetry: only the three
release assets above and the plan-derived title and notes.
