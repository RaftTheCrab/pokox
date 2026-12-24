# 11 — V1.0 Full Client UI, Localization & Accessibility

**Goal:** Replace every remaining prototype/placeholder screen in the full PokoX client with real data-backed UI, full localization, and verified accessibility.

## 1. Existing Verified Foundation
- Rust `poko_shell` (`egui` 0.35 + Classic/Flat themes + bevel/gloss widgets) passes `SHL-01`–`SHL-14` and `cargo clippy`.
- `studio/shared/ui_document/` passes `LOC-01`–`LOC-09` unit tests (`ui_strings`, `ui_extract`, `ui_l10n`, `ui_rtl`, `ui_font_fallback`, `ui_a11y`, `ui_focus`, `ui_input_settings`, `ui_uia`, `ui_android_a11y`).

## 2. V1.0 UI Plan

### 2.1 Real Navigation (Zero Dead Tabs)
For V1.0, `POKO_UI_MODE_FULL` exposes only live, data-backed tabs:
1. **Home / Play:** Featured & Popular games (`DiscoveryRows`), quick-join active arena, and offline mode indicator (`G9`).
2. **Library:** Locally cached/installed `.pkx` scenes + chunked update progress (`G8`).
3. **Bakery (Slice A) / Playground (Slice B):** Launchers with live player counts and latency.
4. **Studio:** Launches the visual Studio editor (`V1-04`).
5. **Settings:** Graphics tier (`A`/`AA`), audio/input bindings (`ui_input_settings`), language selector (`en`, `zh`, `ar`), and theme (`Classic` / `Flat`).

### 2.2 Localization & RTL (`LOC-01`–`LOC-09`)
- Extract all user-facing strings from `poko_shell` and `PokoShellChrome.kt` via `ui_extract` into `assets/strings/{en,zh,ar}/`.
- Verify Arabic (`ar`) RTL layout mirroring (`ui_rtl`) and CJK/Arabic font fallback (`ui_font_fallback`, `SHL-10` IME) in both Windows `poko_shell` and Android Compose.

### 2.3 Accessibility (`UIA` & Android TalkBack)
- **Windows:** Expose button/label/tab roles and focus order through `ui_uia_win32.hpp` so screen readers (NVDA/Narrator) can navigate Connect, Settings, and HUD controls.
- **Android:** Keep private native handles hidden from accessibility (`tools/android/smoke.py` assertion) while exposing Compose controls with proper `contentDescription` (`ui_android_a11y`).
