# 06 — V1.0 Android Slice A & Gate G16 (30 fps)

This spec covers **V1-05** and **V1-06**: moving Android from a UI-shell smoke test to a real 30 fps playable client.

## 1. Current Android Baseline

- `client/android/app/src/main/kotlin/com/poko/client/PokoActivity.kt` & `PokoShellChrome.kt` render Compose navigation (`PokoX`, `Library`, `Store`, `Social`) over an embedded `SurfaceView`.
- `client/android/jni/src/poko_jni_bridge.cpp` manages the opaque native handle (`SHL-15`), surface lifecycle (`SHL-16`), and pause/resume/kill (`SHL-17`).
- Tested on `aykbwsgikzheyp7x` (Android 16) via `tools/android/smoke.py`: all lifecycle, input, rotation, and accessibility checks pass.

## 2. Native Slice A Render & Simulation Loop (`V1-05`)

- **Fixed-timestep thread in `poko_jni_bridge.cpp`:**
  - Drive simulation ticks (`poko_physics` + `poko_mute_program` + `poko_studio_ui_document`) on a deterministic `30 Hz` / `60 Hz` accumulator.
  - Render via GLES 3.0 (`opengl_clear_faults` / GLES backend) or Android Vulkan (`ANativeWindow`) into the `SurfaceView` `EGLSurface` / swapchain.
- **Touch Controls:**
  - Map `MotionEvent` (drag / tap / multi-touch) through `nativeOnTouch` into `ui_events` (for Slice A Bakery taps/buttons) and virtual joystick (for Slice B Playground movement).
- **Asset Bundling:**
  - Package `assets/sprites/bakery/`, `assets/ui/bakery/`, `assets/characters/Poko.pmes`, and `assets/scenes/arena_demo.pkx` into `client/android/app/src/main/assets/` via Gradle task.

## 3. Release Profiling & Gate G16 Verification (`V1-06`)

- **Build:** `./gradlew assembleRelease` (R8/ProGuard enabled, C++ `-O2` / `NDEBUG`, stripped symbols).
- **Test Harness (`tools/android/perf_g16.py`):**
  1. Install Release APK on physical Android 11+ device(s).
  2. Launch Slice A active gameplay (continuous animations + input taps for `60 s`).
  3. Capture both `dumpsys gfxinfo com.poko.client` and native engine frame-time histogram (`poko_frame_stats`) via `logcat` / `adb`.
  4. **Pass criteria (`G16`):**
     - Sustained **>= 30 fps** (`p50 <= 16.6 ms`, `p95 <= 33.3 ms`).
     - `0` ANRs, `0` native crashes, `< 150 MB` PSS memory, stable thermals over `60 s`.
- **Cross-platform determinism (`G2`):** Compare tick hashes from Android arm64 against Windows x64 on the same Slice B input replay.
