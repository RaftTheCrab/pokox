# 14 — V1.0 Release Engineering & Ops Runbook

**Goal:** Define the exact reproducible steps to cut, sign, deploy, and roll back **PokoX V1.0** across Windows, Android, and Linux VPS.

## 1. Versioning & Build Identity

- Version source of truth: `tools/version/` + `poko_version_header` (`pokox --version`, `pokox --build-info`).
- Every V1.0 Release Candidate tag (`v1.0.0-rcN`) must produce a non-dirty `git describe` build string embedded in `pokox.exe`, `pokox_host`, and `app-release.apk`.

## 2. Windows Release Artifact (`PokoX-1.0.0-win64`)

1. Configure Release build (`-DCMAKE_BUILD_TYPE=Release -DPOKO_WITH_SDL_PLATFORM=ON -DPOKO_WITH_SHELL_BRIDGE=ON`).
2. Run full CTest suite + `cpack --config CPackConfig.cmake`.
3. Verify clean-folder extraction (no VC++ dev env or repo tree on `PATH`):
   - `pokox.exe --version` exits `0`.
   - `pokox.exe` launches the unified client UI and connects to `wss://` staging.
4. Generate SHA-256 checksums and signed release manifest (`poko_publish_tool`) for `PUB-07` version routing.

## 3. Android Release Artifact (`app-release.apk` / `.aab`)

1. Build `cd client/android && ./gradlew clean test assembleRelease bundleRelease`.
2. Sign with release keystore (`client/android/build/signing/` — never committed to git).
3. Run `python tools/android/smoke.py --apk app/build/outputs/apk/release/app-release.apk` and `python tools/android/perf_g16.py` on physical Android 11+ hardware (`G16`: `>= 30 fps`).

## 4. Linux VPS Host Deploy & Rollback

1. Build `pokox_host` on Linux (`-DCMAKE_BUILD_TYPE=Release`).
2. Verify `/etc/poko/host.env` (`chmod 0600`) contains `POKO_TICKET_SECRET` and Firebase verifier config.
3. Deploy binary + `assets/rules/` + `assets/scenes/`, reload `systemd` (`systemctl restart pokox-host`), and verify Caddy/Nginx `wss://` health check.
4. **Rollback:** Keep `pokox_host.prev` symlinked; on error, flip symlink back, `systemctl restart pokox-host`, and trigger `idn-07` kill-switch if an active exploit is detected.
