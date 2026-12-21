# 33 — CI Coverage and Cost (P6 D7)

**Goal:** Make the Actions spend auditable. Every CI job is listed with its
measured runner-minutes and the reason it is in or out of the per-PR gate.
Deliberate non-additions are recorded with the same rigor as additions —
"we considered it and priced it" is the point of this document.

Measured wall-clock durations are per-job, read from the GitHub Actions API
this session (runs 50699524811, 50697762634, 50697275352 on
`release/od5-p6-hardening-20261221-025034`; analysis run 47994831598 of
2026-12-08). Durations vary with cache warmth; the range is shown where it
matters. The repo is public, so GitHub-hosted Linux runners are not billed
against a minute quota — the spend concern is wall-clock, cache pressure, and
the Windows/macOS runners that bill at multipliers even for public repos.

## 1. Per-PR gate (pr.yml + reusable ci.yml)

Runs on every PR into `main` and `release/*`. Total measured spend:
**~11–25 runner-minutes per PR** (sum of parallel jobs, each billed
separately); typical ~14.

| Job | Runner | Measured | In/out rationale |
|---|---|---|---|
| Linux GCC (dependency-free) | ubuntu-24.04 | 3m40s–5m33s | **In.** The cheapest full C++ build+ctest pass, warnings-as-errors, runs the two-client e2e. The backbone of the gate. |
| Linux GCC (OpenSSL) | ubuntu-24.04 | 3m16s–5m19s | **In.** Verified SIGNIN (RSA) and the live e2e only exist with a crypto backend; the dependency-free job proves the tree also builds with none. |
| Linux GCC (render, lavapipe) | ubuntu-24.04 | 2m06s–12m12s | **In.** The only job that pays the vcpkg/DiligentCore cost; pixel-hash regression on a software rasterizer (`visual_output_verified: false` — hardware acceptance stays the documented manual gate). Cache warmth explains the 2m–12m spread. |
| Node control-plane tests | ubuntu-24.04 | 12–14s | **In.** Zero dependencies, seconds not minutes; gates the 401/429 contract surface. |
| Node portal tests (Postgres) | ubuntu-24.04 | 48–54s | **In.** Migration up + ledger reconciliation + portal vitest against a real Postgres 17 service container. |
| MSVC path filter | ubuntu-24.04 | 5s | **In.** The seconds-long price of keeping the Windows job off portal-only PRs. |
| Windows MSVC (dependency-free) | windows-latest | green run 2026-12-21: **9m15s**; first run 8m32s surfaced 5 test failures (W-1 below + CRLF, both fixed in this PR) | **In, path-filtered.** Compiles the Windows-only targets nothing else builds — `poko_client_token_vault` (CLI-02), `poko_client_update_manifest` (CLI-01), `poko_publish_signing`/`poko_publish_tool` (PUB-01), the PUB-03/PUB-04 publishing gates — and runs their tests. The shipped platform is Windows; until this job, the demo ZIP was built only on an operator laptop. Skipped on portal/backend/docs-only PRs. Excluded from its ctest run, both named: `pokox_wss_live_probe` (dials the production endpoint — no live service in a PR gate) and `version_integration` (already gates every PR on Linux; its Windows failure is finding W-1 below). |

### Known Windows findings (surfaced by the MSVC job, not silently dropped)

- **W-1 — version stamp does not refresh after tagging on windows-latest.**
  `version_integration` (already gating on Linux per-PR) builds a fresh
  source copy in a temp repo, tags it, rebuilds, and asserts the binary
  reports the tag. On Windows the rebuilt binary kept reporting
  `PokoX build: unversioned` after `git tag Zulu`
  (run 50718847068, job 156506328601, 2026-12-21). The same sequence passes
  on Linux, so the suspect is the build-time regeneration path
  (`tools/version/cmake/generate_version.cmake` custom target or its Ninja
  relink behavior on Windows). Unresolved: needs a Windows repro. This
  matters beyond CI — the D4 tag-cut Release workflow stamps versions on
  Windows, so fix before the first tag-cut; ticketed, not accepted.

## 2. Opt-in analysis matrix (analysis.yml via ci-once.yml)

Report-only, every job `continue-on-error`. Runs only when ci-once.yml itself
is edited — 18 runs to date. Total ≈ **44 runner-minutes** per one-shot.

| Job | Measured (run 47994831598) | Rationale |
|---|---|---|
| GCC strict warnings + flaky tests | 4m58s | ~25 warning flags; `--schedule-random --repeat until-fail:3`. Report-only: the warning backlog is large and the flaky-hunt needs a human reader. |
| GCC ASan + UBSan | 9m30s | RelWithDebInfo + sanitizers, findings summarized. Stays report-only — see §3. |
| clang-tidy-18 | 12m24s | compile-db over project sources, `_deps` excluded. |
| cppcheck | 37s | warning/performance/portability profiles. |
| libFuzzer (4 harnesses × 4 min) | 16m54s | bytecode, cbor, lexer, pokomesh; ASan+UBSan+fuzzer builds. |

## 3. Deliberate non-additions

| Considered | Decision | Rationale |
|---|---|---|
| Unconditional Windows MSVC job on every PR | **Rejected** | An unconditional job triples per-PR minutes for portal-only, backend-only and docs PRs that cannot break an MSVC build. The path filter (§1) buys the same coverage where it can break. |
| MinGW build job | **Rejected** | Marginal signal over GCC; the ci-once run-5 history documents the libstdc++ `-Wundef` storm inside `bits/std.cc`. Cost without a decision it would change. |
| Clang build/test job | **Rejected** | Clang coverage already arrives via the clang-tidy parse pass; a full Clang link+test target adds a third compiler matrix column for findings GCC and MSVC do not already catch. |
| macOS job | **Rejected** | No macOS deliverable exists in plan 14; pure spend at macOS multiplier rates. |
| ASan/UBSan promoted to a required per-PR job | **Deferred** | The recipe is proven in the analysis matrix (9m30s); the cost is per-PR minutes on every C++ PR. Stays report-only until the P6 load/security waves make memory-safety regressions the live risk; revisit then. |
| Android emulator job | **Rejected** | 2.5× minutes for a signal the documented physical-device gate (G16 ≥ 30 fps, plan 06/12) answers better. The Gradle compile+unit-test job (below) is the CI gate. |
| Signing step in CI | **Rejected for V1** | Locked in the P6 spec: private signing keys never leave the operator machine; CI holds no private signing key. The tag-cut workflow (D4) builds and attaches; the operator script signs. |

## 4. Android Gradle job (cost recorded under D6)

The Android CI job belongs to deliverable D6 and its measured minutes are
recorded there when it lands. Planned shape per D6: `./gradlew assembleDebug`
+ unit tests on ubuntu runners, a few minutes per Android-touching PR, plus
the one-off native-packaging build. This document records the interface so
the spend stays auditable from one place: **the D6 job's measured cost is
appended to §1 when its PR merges.**

## 5. Release-cut workflow (D4 interface)

The tag-cut/manual-dispatch release workflow (D4) runs only on tags or
manual dispatch — steady-state per-PR cost is zero. Its measured minutes
belong to D4's delivery; recorded here when it lands.

## 6. Plan-12 true-up

Plan 12's gate matrix (§1 there) described the target state, not the CI
reality; it is trued up in this PR to name the jobs that actually gate
(Linux GCC ×2, render, node ×2, path-filtered MSVC) and to point the
"every commit" rows at the opt-in analysis matrix. The plan-12 rows that
remain manual (device smoke, clean-folder package, hardware visual review)
are unchanged — they are physical-device or release-cut gates, not CI jobs.
