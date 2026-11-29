# PokoX — Project Root

This is the PokoX working copy. Everything needed to plan and to prepare character assets lives here.

## Current scaffold status

- The seven main directories have README stubs (INF-01 scaffold acceptance).
- INF-02 is in progress: the minimal build and all five dependency link checks pass on Linux. Windows MSYS2 and MSVC acceptance checks remain outstanding; see [build status](docs/build.md).
- INF-03 flag contracts and tests have been added. Windows and D3D12-enabled verification remain outstanding; the approved ordering exception is recorded in the [work queue](docs/plan/02-work-queue.md).
- INF-04 CI configuration is in `.github/workflows/ci.yml` and runs on GitHub (around 40 runs to date, last fully green run 2026-11-24); Actions billing must stay settled for jobs to start. See [build status](docs/build.md).
- INF-05 adds a shared [golden-file harness](tools/testutils/harness/README.md), with tests and fixtures organized under `tools/testutils/`.
- INF-06 adds [Git-tag build version metadata](tools/version/README.md); untagged source archives report `unversioned`.
- ENG-01 adds the platform interface. ENG-02 adds an optional SDL3 window backend and demo; dummy-driver, virtual X11 and real Windows MinGW checks pass. Windows MSVC/Android platform validation and infrastructure gates remain open. See [platform module](engine/platform/README.md).
- ENG-01/ENG-02 lifecycle tests have been strengthened, including dependency-free fault injection against the actual backend source. Production behavior is unchanged; MSVC/Android acceptance remains open. See [hardening evidence](docs/eng01-eng02-hardening-evidence.txt) and [Windows laptop evidence](docs/eng03-windows-laptop-evidence.txt).
- ENG-03 completed its window/platform work (Vulkan-window intent, size queries, borrowed SDL-window access, Diligent/Vulkan clear-color demo; 120 clear/present frames on a real Windows AMD GPU via MSYS2 MinGW). Engine work has continued through ENG-60–65: a deterministic fixed-point sim physics path (broadphase, GJK/EPA narrowphase, sequential-impulse solver), a character controller over it, and a visual f32 solver + soft-body path. The Mute compiler/VM (MUT-01–55) includes SSA lowering, an emitter, verifier, optimizer and stdlib. See [ENG progress](docs/eng-progress.md) and [Mute](mute/README.md).
- The determinism gates G1/G2 are accepted, and the server wave has landed: `server/identity` (IDN-01..04: sign-in account records, device TOFU binding, OTP step-up, velocity/impossible-travel), `server/net` (NET-01..09: UDP echo, BitBuffer, frames + HMAC replay window, delta encoding, the two-cube demo, XOR-FEC, WebSocket fallback, jitter buffer, ChaCha20-Poly1305), `backend/storage/postgres` (BAK-01: the canonical schema with an idempotent runner) and `server/authority` (BAK-02..08: session authority, .pkB schema arrival with projected-hash packing, fixed-cost assert rules, the projected-hash/sequence-window gate with the spec-05 penalty model, and the replay-ring recorder) and `server/matchmaker` (BAK-09: spec-07 allocation pipeline with the 20-CCU platform cap and 30-second HMAC tickets). Current suite: 131/131 tests passing. See [server](server/README.md) and [backend](backend/README.md).
- [Actual directory structure](docs/structure.md) records the current layout; [the original planned inventory](docs/structure-plan.md) is retained for reference. Update the structure and relevant status documents whenever implementation or layout changes.

## Where things are

| Path | Contents |
|---|---|
| `docs/plan/README.md` | **Start here** — index of all 31 planning specs |
| `docs/plan/00-decision-log.md` | Every locked decision, including rejected options |
| `docs/plan/01-roadmap-and-gates.md` | Phases, hard gates G1–G17, pre-mortem |
| `docs/plan/02-work-queue.md` | The ordered, dependency-resolved task queue (first commit: INF-01) |
| `docs/plan/03`–`28` | Full system specs: architecture, Mute, `.pkB`, network, economy, moderation, engine, shells, UI, assets, identity, legal, simulator |
| `docs/plan/29-boyr6-character-adaptation.md` | Historical record of the removed BoyR6/BlockyR6 study rigs |
| `docs/legal/` | Legal document drafts (counsel review required before ship) |
| `docs/build.md`, `docs/structure.md`, `docs/repos.md` | Current build status, actual folder inventory, and repository proposal |
| `assets/characters/` | **Poko**, the PokoX player character: source, scripts, textures, GLB export and renders |

## Character assets

[**Poko character guide**](assets/characters/Poko.md): Poko is PokoX's own player character — an original blocky R6 avatar modelled from scratch in `assets/characters/Poko.blend`: six parts plus a replaceable face decal, a 32-sided cylinder head with 0.31-stud bevelled edges, a 7-bone rigid R6 rig, 20 attachments and four 30 fps clips (`Poko_Idle`, `Poko_Walk`, `Poko_Run`, `Poko_Wave`). It is proprietary work owned by the project. The BoyR6 and BlockyR6 study rigs that earlier drafts of this README described were reference material; they have been removed from the tree and are not part of the pipeline.

| File | Status |
|---|---|
| `assets/characters/Poko.blend` | Editable source (Blender 5.3) |
| `assets/characters/export/Poko.glb` | glTF 2.0 interchange — skinned, embedded textures, 4 clips |
| `assets/characters/export/Poko_Manifest.json` | Dimensions, bones, R6 map, attachments, UV layout, clip lengths |
| `assets/characters/textures/` | Generated 1024×1024 body colour atlas and 512×512 face decal |
| `assets/characters/scripts/` | Build, texture, animate, export, render and verify scripts |
| `assets/characters/renders/` | 14 verification renders (six views, head close-up, rig, poses, UV, reimport) |

Rebuild from `assets/characters/` with `scripts/build_textures.py`, `build_poko.py`,
`animate_poko.py`, `render_views.py` and `export_poko.py`, then check the result with
`verify_poko.py` and `verify_glb.py`; the exact commands are in the guide. Regeneration
overwrites the blend, both textures, every render and the export.
`docs/plan/29-boyr6-character-adaptation.md` is kept only as the history of the removed
study rigs.

## Important caveat

Poko is a **prepared source asset**, not an engine-runtime asset. PokoX will load PokoMesh + KTX2 chunks from a signed `.pkx`; the glTF→PokoMesh importer (task AST-04) is not implemented yet. See `assets/characters/Poko.md` and `docs/plan/15-assets.md`.

## Live Blender

The historical `mcp_client.py` + `load_live_blocky.py` scripts talk to the BlenderMCP addon on `127.0.0.1:9876` while Blender is running. The live loader scripts contain machine-specific paths and must be configured for the current machine. This is a session-local socket, not a WorkBuddy integration.
