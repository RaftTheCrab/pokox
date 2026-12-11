# 06 — V1.0 Android Slice A & Gate G16 (30 fps)

**Current state:** `com.poko.client` (`app-debug.apk`) passes all Compose UI shell, rotation, lifecycle, and touch-to-JNI smoke checks on physical hardware (`aykbwsgikzheyp7x`, Android 16). However, it only renders the Compose shell + native handle counter, not the actual 3D Slice A game.

## 1. Wire Native Slice A Render Loop into `SurfaceView`

- Connect `client/android/jni/src/poko_jni_bridge.cpp` to the real engine render loop (GLES3 / Vulkan backend + `Poko` assets).
- Run a fixed-timestep simulation (`60 Hz` or `30 Hz` physics/Mute tick) decoupled from presentation, matching Windows determinism (`G2`).
- Map Android touch gestures (virtual joystick / drag-orbit / tap-action) to the same input path used by Windows.

## 2. Release Build & Real 30 fps Profiling (`G16`)

- Profile a **Release** APK (not Debug) on physical Android 11+ hardware (`aykbwsgikzheyp7x` and a baseline Android 11 device if available).
- Measure **both** UI/Compose (`dumpsys gfxinfo`) and native `SurfaceView` / Vulkan/GLES frame times over a 60-second active gameplay run:
  - Target: **>= 30 fps** sustained (`p95 <= 33.3 ms`, `0` ANRs, `0` thermal/OOM crashes).
- Save reproducible logs and frame traces under `artifacts/android-g16/`.

## 3. Android Distribution Readiness

- Signed release `.apk` / `.aab` config (`client/android/build/signing/`).
- Sideload & update verification (`pokox_publishing_apk_sideload_test` path).
