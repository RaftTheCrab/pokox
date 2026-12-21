# 12 — V1.0 Test, CI/CD & Release Verification Matrix

**Goal:** Ensure no regression ever slips into `main` or a release package by standardizing automated checks across Windows, Linux/VPS, and Android.

> **Trued up 2026-12-21 (P6 D7).** This matrix originally described the
> target state; the tables below now name what actually gates and where.
> Measured per-job runner-minutes and the in/out rationale for every CI job
> (including the deliberate non-additions) live in
> `docs/plan/33-ci-coverage-and-cost.md` — that document is the auditable
> record; this file keeps the gate list.

## 1. Automated Gate Matrix

| Check | Command / Tool | Frequency | Pass Criteria | CI status (2026-12-21) |
|---|---|---|---|---|
| **Core & Server Suite (Linux GCC, dependency-free)** | `ci.yml` `linux-nodeps` (`ctest --no-tests=error`, two-client e2e) | Every PR into `main`/`release/*` | All tests pass, 0 warnings | **Gating** (pr.yml) |
| **Verified SIGNIN suite (Linux GCC + OpenSSL)** | `ci.yml` `linux-openssl` | Every PR | All tests pass, 0 warnings | **Gating** (pr.yml) |
| **Render acceptance (lavapipe)** | `ci.yml` `linux-render`, pixel-hash vs golden | Every PR | `pokox_scene*` pass; `visual_output_verified: false` — hardware acceptance is the documented manual review | **Gating** (pr.yml, software rasterizer only) |
| **Control-plane contract tests** | `node --test backend/workers/control/tests/*.test.ts` | Every PR | All pass | **Gating** (pr.yml) |
| **Portal + Exchange reconciliation (Postgres)** | `npx vitest run` + `od4_exchange_db.test.ts` vs Postgres 17 | Every PR | All pass, ledger conserved | **Gating** (pr.yml) |
| **Windows MSVC build (Windows-only targets)** | `ci.yml` `windows-msvc` on windows-latest: token vault (CLI-02), update manifest (CLI-01), publish signing (PUB-01), publishing gates (PUB-03/04) | Every PR touching engine/client/server/studio/mute/tools or the build graph | All tests pass, 0 warnings | **Gating, path-filtered** (P6 D7) |
| **Strict Compiler Warnings (GCC, ~25 flags)** | `analysis.yml` `strict-warnings` | Opt-in (ci-once.yml edit) | Report-only | **Report-only** |
| **AddressSanitizer / UBSan** | `analysis.yml` ASan+UBSan job | Opt-in (ci-once.yml edit) | Report-only; findings summarized | **Report-only** (per-PR promotion priced and deferred, doc 33 §3) |
| **clang-tidy / cppcheck / libFuzzer** | `analysis.yml` | Opt-in (ci-once.yml edit) | Report-only | **Report-only** |
| **Rust Linter** | `cargo clippy --all-targets -- -D warnings` | Every `poko_shell` edit | `0` warnings, `0` errors | **Manual** (no CI job; shell bridge work is local) |
| **Net Soak Probe** | `tools/verify/run-soak-0f34ae74.ps1` (`50 ms` gap) | Every host/matchmaker edit | `100/100` join, `100/100` reconnect, `0` errors | **Manual** — the script path is archived (tools/archive/2026-12-od8-diagnostics/); replaced by the P6 D2 load harness when it lands |
| **Clean-Folder Package** | `cpack` + extract + `Play.bat` / `--frames 5` | Every demo/release cut | Exit `0`, `0` missing DLL/asset errors | **Manual** (release-cut workflow is D4) |
| **Android Device Smoke & G16** | `tools/android/smoke.py` + `perf_g16.py` | Every Android edit | All smoke checks pass; Release >= 30 fps | **Manual** (physical device; the Gradle compile+unit-test CI job is D6) |

## 2. CI/CD Workflow (GitHub Actions)

What actually runs, after the P6 D7 expansion (measured costs in doc 33):

- **Per-PR (pr.yml → ci.yml):** Linux GCC dependency-free, Linux GCC OpenSSL,
  Linux render (lavapipe), Node control-plane, Node portal (Postgres), and a
  **path-filtered Windows MSVC job** (windows-latest) that finally compiles
  the `if(WIN32)`-gated targets — token vault, update manifest, publish
  signing, publishing gates — plus their tests. Portal/backend/docs-only PRs
  skip the Windows job.
- **Opt-in one-shot (ci-once.yml → analysis.yml):** strict warnings,
  ASan/UBSan, clang-tidy, cppcheck, libFuzzer — all report-only.
- **Android job:** `./gradlew assembleDebug` + unit tests — lands with D6;
  cost recorded under D6's numbers (doc 33 §4).
- **Release Tag (`v1.0.x`):** Cuts the Windows ZIP in Release mode with a
  `SHA256SUMS` file and an ed25519 artifact signature (D4); signed Android
  APK per D6. The tag-cut workflow is D4's deliverable; until it lands, the
  demo ZIP is cut by the operator script.
