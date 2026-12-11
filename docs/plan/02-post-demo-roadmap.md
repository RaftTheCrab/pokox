# Phase 2 — Post-Demo Roadmap

Only start this phase after **Phase 1** ([`01-playable-demo-plan.md`](01-playable-demo-plan.md)) feels good in a live two-machine playtest.

## 1. Real Game Content & Studio Polish
- Expand **Slice A** (*Poko Bakery*) and **Slice B** (*Poko Playground*) into complete playable loops (`GAME-10`–`GAME-15` in [`old/02-work-queue.md`](old/02-work-queue.md)).
- Build the visual Studio scene editor window on top of `poko_studio_min` (`SceneEditor::run_rule_preview` + `.pkx`/`.pkb` export).

## 2. Android Slice A Performance (`G16`)
- Run the actual 3D Slice A game loop (not just the Compose UI shell) on physical Android hardware and verify steady **30 fps** (`<= 33.3 ms` frame time).

## 3. Production Security & Launch Gates (`G18`)
- Put a **TLS reverse proxy** (`wss://`) in front of `pokox_host --ws-port`.
- Complete formal security verification for `PENT-01`–`PENT-07` (`G18`) and close any remaining deferred `ENG-*` / `MOD-05` items needed for public launch.
