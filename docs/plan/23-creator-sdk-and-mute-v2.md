# 23 — Creator SDK & Mute Language V2.0 Spec

**Goal:** Make creating games in PokoX genuinely pleasant for external creators—starting with `.mute` ergonomics and Studio hot-reload.

## 1. Mute Language V2.0 Enhancements (`mute/`)

Currently `demo_arena_score.mute` notes: *"This subset of Mute has functions and `if` but no local variables yet, so hostcall reads are spelled out at each use."*

- **Local bindings (`let` / `var`):** Add scoped local variables in `mute/src/parser/statement.cpp` + `lower.cpp` so creators can write `let p = entity_at(2, 0);` cleanly without repeating hostcalls.
- **Loops (`while` / bounded `for`):** Bounded iteration with compile-time/VM instruction-budget enforcement (`kTickBudget` preserved).
- **Fixed-size structs & arrays:** Value-type structs (`Vec2`, `PlayerState`) with deterministic memory layout and zero heap allocation in the VM.
- **Strict compatibility:** All V1 `.mute` programs and `mute_*_golden` fixtures continue to compile and produce identical bytecode hashes.

## 2. Creator SDK & Studio Hot-Reload (`studio/`)

- **One-command project scaffold (`poko_studio_min --new <game>`):** Generates `scene.pkx`, `schema.pkb`, `rule.mute`, and `assets/` ready to test.
- **Hot-reload (`ui_hot_reload`):** Editing `rule.mute` or `.ui.json` recompiles and restarts `SceneEditor::run_rule_preview()` within `< 200 ms`, showing lexer/parser/semantic diagnostics with line/column numbers.
- **Creator Docs & Templates:** Ship 3 starter templates (Arena Tag, Bakery Clicker, Obstacle Course) on the Web Portal (`/docs`).
