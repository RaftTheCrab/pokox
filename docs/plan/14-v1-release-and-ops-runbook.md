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
5. D4 (OD-5): cut the package with the **Release cut** workflow (`.github/workflows/release.yml` — tag `v*` push or manual dispatch; builds in Release mode, enforces the package content gate, attaches `PokoX-Win64.zip` + `SHA256SUMS`), then sign and publish per `tools/release/README.md` — the operator script verifies the checksums, signs with the minisign-format key (private key stays on this machine, never in CI), and **self-checks the signature against the committed public key** before uploading the `.minisig`.

## 2a. Release signing keys & rotation (D4, OD-5)

Two independent Ed25519 keys; the private halves never live in git or CI:

- **Release records** (`developer_sig` on the manifest route): seeded from
  `POKO_RELEASE_SECRET` in the control-plane environment — a secret separate
  from the ticket secret, so one compromise cannot forge the other's
  credentials. Public half committed at
  `third_party/ed25519/poko_release_anchor.h`, baked into the client
  (SceneDelivery verifies at Join, before any chunk fetch or cache write) and
  the Studio publish CLI (receipt check).
  **Rotation:** set a new `POKO_RELEASE_SECRET`, run
  `node tools/release/derive-anchor.mjs`, commit the new anchor,
  **re-publish every live release** (records re-sign on publish), and ship a
  client update with the new anchor — builds verify with the key baked into
  their own binary, so old builds keep trusting old signatures until they
  update.
- **Release artifacts** (`.minisig` over `PokoX-Win64.zip`): minisign-format
  keypair generated once on the operator machine
  (`tools/release/keygen.ps1`); public half committed at
  `tools/release/pokox-release.pub`. Back the secret key up offline — **loss
  past the first signed release is unrecoverable** (update compatibility
  breaks; document the replacement key alongside). **Rotation:** new
  keypair → commit the new `.pub` → re-sign the current release → keep the
  old public key documented so previously distributed archives stay
  verifiable.

## 3. Android Release Artifact (`app-release.apk` / `.aab`)

1. Build `cd client/android && ./gradlew clean test assembleRelease bundleRelease`.
2. Sign with release keystore at `%USERPROFILE%\.poko-release\poko-upload.jks`,
   wired through the gitignored `client/android/keystore.properties` (or
   `POKO_RELEASE_*` env vars) — never committed to git. (This plan originally
   named `client/android/build/signing/`; the implementation, PR #47 / commit
   `243adc81`, postdates the plan and uses the laptop-held path. See
   `tools/release/README.md` for the bootstrap, backup, and rotation runbook.)
3. Run `python tools/android/smoke.py --apk app/build/outputs/apk/release/app-release.apk` and `python tools/android/perf_g16.py` on physical Android 11+ hardware (`G16`: `>= 30 fps`).

## 4. Linux VPS Host Deploy & Rollback

1. Build `pokox_host` on Linux (`-DCMAKE_BUILD_TYPE=Release`).
2. Verify `/etc/poko/host.env` (`chmod 0600`) contains `POKO_TICKET_SECRET` and Firebase verifier config.
3. Deploy binary + `assets/rules/` + `assets/scenes/`, reload `systemd` (`systemctl restart pokox-host`), and verify Caddy/Nginx `wss://` health check.
4. **Rollback:** Keep `pokox_host.prev` symlinked; on error, flip symlink back, `systemctl restart pokox-host`, and trigger `idn-07` kill-switch if an active exploit is detected.
