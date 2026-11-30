# Project Poko (PokoX) — ML AI Code Rules

This is a **universal C++23 / Vulkan / OpenGL / Mute / GLB→PMES game engine & studio platform** (NOT Roblox).
`.agent-sync/` is removed and unused.

## Obsidian Vault
Long-term project memory lives in `PokoX-Obsidian/` (`PokoX-Obsidian/Home.md`). Read only the notes relevant to the current task.

## Mandatory Rules
1. **Graphify first:** Run `graphify query "<question>"` before raw grep/file reads; run `graphify update .` after code edits.
2. **Use all PokoX skills (`.mlai/skills/`):**
   - C++ / Build / Safety: `modern-cpp`, `msvc-toolchain`, `address-sanitizer`, `game-engine-dev`, `variant-analysis`
   - 3D / Maps / Voxel / VFX / UI: `universal-3d-pipeline`, `universal-map-builder`, `universal-stud-voxel`, `effekseer-vfx`, `vfx-review`, `ui-design`, `cad-skill-main`, `gamedev-*`
   - Planning & Verification: `brainstorming`, `writing-plans`, `systematic-debugging`, `test-driven-development`, `verification-before-completion`
3. **Build on Windows:** Use NMake (`cmake -S . -B .tmp-build/poko -G "NMake Makefiles"`), never Ninja.
4. **Evidence:** Always run tests/builds/screenshots (`capture_viewport` / `look`) before calling anything done.
5. **Explicit git commits:** `git commit -- <path>` only. Never `git add -A`, `git reset`, or `git clean`.
