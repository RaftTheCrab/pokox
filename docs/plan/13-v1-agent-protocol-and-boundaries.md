# 13 — V1.0 AI Agent Execution Protocol & Module Boundaries

This document defines the exact rules, module lanes, and invariants that any AI coding agent **must** follow when executing rows from [`08-execution-queue.md`](08-execution-queue.md).

## 1. Parallel Agent Lanes (Zero-Conflict Ownership)

Never run two editing agents on the same lane concurrently:

| Lane | Owned Directories | Forbidden Edits |
|---|---|---|
| **Lane A — Windows Client & Shell UI** | `client/windows/bridge/`, `client/windows/net/control/`, `engine/platform/` | `server/`, `client/android/`, `mute/` |
| **Lane B — Server, Matchmaker & Security** | `server/host/`, `server/matchmaker/`, `server/authority/`, `server/economy/`, `server/moderation/`, `server/publishing/`, `server/identity/`, `server/net/`, `server/tests/` | `client/`, `studio/`, `engine/` |
| **Lane C — Engine, Physics & Studio** | `engine/foundation/`, `engine/render/`, `engine/rhi/`, `engine/physics/`, `engine/resource/`, `engine/scene/`, `studio/` | `server/`, `client/android/` |
| **Lane D — Android & Mobile** | `client/android/` | `server/`, `client/windows/`, `studio/` |
| **Lane E — Backend Control Plane & Infra** | `backend/` | `client/`, `engine/`, `studio/`, `mute/` |
| **Lane F — Website & Web Portal** | `web/` | `engine/`, `mute/`, `client/` |
| **Coordinator (Lead)** | `CMakeLists.txt`, `docs/plan/`, `tools/package/`, `tools/verify/`, `.github/` | — |

## 2. Hard Engineering Invariants (Fail-Closed)

1. **Untrusted input:** All CBOR, `.pkx`, `.pmes`, `.ktx2`, WebSocket frames, UDP datagrams, and Mute source/bytecode are untrusted. Always bounds-check lengths, cap allocations, and reject malformed data cleanly (never crash/UB).
2. **Floating-point determinism:** Never enable `/fp:fast` or `-ffast-math` on `poko_mute_evaluator`, `poko_mute_math`, `poko_mute_stdlib_math`, or `poko_physics`. Preserve `poko_fp_strict_flags` and MXCSR trap masking.
3. **Auth & Tickets:** Never accept client-claimed `expires_tick`, `user_id` without verification in production, or unmasked client WebSocket frames (F-07). Nonces are strictly single-use (`ReconnectFlow`, F-08).
4. **Economy:** Offline play grants **0 Pokoins** (`G9`). Every transaction uses an idempotency key and preserves ledger conservation (`G10`).
5. **No hidden stubbing:** Never silence a failing test by loosening assertions or mocking away the behavior under test.

## 3. Mandatory Verification Before Marking Any Row `Done`

Every completed row must pass **all** applicable checks *after the final edit*:
1. **Core CTest:** `ctest --test-dir build-verify-509b2feb -C Debug --output-on-failure -j 6` (`100%` pass).
2. **SDL + Shell CTest** (if touching `client/windows/`, `engine/`, `studio/`): `ctest --test-dir build-win-sdl-shl -C Debug --output-on-failure -j 12` (`100%` pass).
3. **Strict Warnings:** `cmake --build build-wx2 --config Debug --parallel 6` (`/W4 /WX /permissive-`, `0` warnings).
4. **Rust Clippy** (if touching `poko-shell/`): `cargo clippy --manifest-path client/windows/bridge/poko-shell/Cargo.toml --all-targets -- -D warnings`.
5. **AddressSanitizer** (if touching `server/`, `net/`, `mute/`, `engine/resource/`, `engine/scene/`): rebuild and run affected targets in `build-verify-asan-509b2feb` with `ASAN_OPTIONS=detect_leaks=0`.
6. **Clean commit:** Commit locally with a scoped message (`feat(...)` / `fix(...)`); never push unless explicitly requested.
