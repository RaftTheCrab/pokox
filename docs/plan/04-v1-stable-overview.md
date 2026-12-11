# 04 — Final Stable Version 1.0 Overview

**Starts:** After the Dec 22 demo is playtested and fun.  
**Goal:** Ship a complete, public-ready **PokoX V1.0** across Windows and Android—with real games, a visual Studio editor, live distribution/updating, and all security/performance gates (`G8`–`G18`) signed off.

## 1. V1.0 Milestones

| Milestone | Focus | Key Exit Criteria |
|---|---|---|
| **M1 — Content & Studio** | Slice A (*Poko Bakery*), Slice B (*Poko Playground*), Visual Studio | Two complete playable games (`GAME-10`–`15`); visual Studio creates, previews, and exports `.pkx`/`.pkb` |
| **M2 — Android Gameplay (`G16`)** | Native 3D Slice A loop on Android | Sustained **30 fps** (`<= 33.3 ms`) on physical Android 11+ hardware with touch controls |
| **M3 — Live Ops & Delivery** | Public VPS (`wss://`), live patcher/publisher lane, moderation | `G8` chunk resume, `G12` publish gates, `G13` 2-mod audit, `MOD-05` live |
| **M4 — Security & Launch (`G18`)** | Formal pentest, economy abuse, fuzzing, final soak | All `PENT-01`–`07` checks passed; 20-CCU + 5% packet loss soak (`G17`) passed |

## 2. Release Standards for V1.0

1. **Zero unverified UI:** Every visible screen (Home, Library, Play, Pause, Settings, Studio) is functional; anything deferred to V1.1+ is removed from V1.0 navigation.
2. **All build profiles green:** Debug, Release, `/W4 /WX`, AddressSanitizer (`build-verify-asan`), `cargo clippy`, and Android Gradle release build.
3. **All Gates G1–G18 signed off** with reproducible logs/artifacts in `artifacts/`.
