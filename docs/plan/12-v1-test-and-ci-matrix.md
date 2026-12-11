# 12 — V1.0 Test, CI/CD & Release Verification Matrix

**Goal:** Ensure no regression ever slips into `main` or a release package by standardizing automated checks across Windows, Linux/VPS, and Android.

## 1. Automated Gate Matrix

| Check | Command / Tool | Frequency | Pass Criteria |
|---|---|---|---|
| **Core & Server Suite** | `ctest --test-dir build-verify -j 6` | Every commit | `240/240` (and growing) pass |
| **SDL3 + Shell Bridge** | `ctest --test-dir build-win-sdl-shl -j 12` | Every UI/platform edit | `255/255` pass (`SDL3.dll` present) |
| **Strict Compiler Warnings** | `build-wx2` (`/W4 /WX /permissive-`) | Every PR / release | `0` warnings, `0` errors |
| **Rust Linter** | `cargo clippy --all-targets -- -D warnings` | Every `poko_shell` edit | `0` warnings, `0` errors |
| **AddressSanitizer** | `build-verify-asan` (`ASAN_OPTIONS=detect_leaks=0`) | Every net/host/VM edit | `100%` pass, `0` sanitizer errors |
| **Net Soak Probe** | `tools/verify/run-soak-0f34ae74.ps1` (`50 ms` gap) | Every host/matchmaker edit | `100/100` join, `100/100` reconnect, `0` errors |
| **Clean-Folder Package** | `cpack` + extract + `Play.bat` / `--frames 5` | Every demo/release cut | Exit `0`, `0` missing DLL/asset errors |
| **Android Device Smoke & G16** | `tools/android/smoke.py` + `perf_g16.py` | Every Android edit | All smoke checks pass; Release >= 30 fps |

## 2. CI/CD Workflow (GitHub Actions)
- **Windows job:** Ninja + MSVC 19.44, `/W4 /WX`, CTest, `cargo clippy`, and `CPack` artifact upload.
- **Linux job:** GCC/Clang + ASan/UBSan + `pokox_host` deploy artifact.
- **Android job:** `./gradlew test assembleRelease` + unit JNI checks.
- **Release Tag (`v1.0.x`):** Cuts signed Windows ZIP/installer, signed Android AAB/APK, and SHA-256 manifest for `PUB-07` version routing.
