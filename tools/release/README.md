# tools/release — signed, verifiable releases (P6 D4)

The release chain has two independent Ed25519 keys and one workflow. CI never
holds a private signing key; the private material never leaves the operator's
machine.

## The pieces

| What | Key | Where the private half lives |
|---|---|---|
| **Release records** (`developer_sig` on `/v1/games/:w/manifest`) | Ed25519 seed derived from `POKO_RELEASE_SECRET` (domain-separated SHA-256; `backend/workers/control/src/release-sig.ts`) | The control-plane environment (operator-held secret); the public half is committed at `third_party/ed25519/poko_release_anchor.h` and baked into the client + Studio CLI |
| **Release artifacts** (`PokoX-Win64.zip.minisig`) | minisign-format keypair | `%USERPROFILE%\.poko-release\pokox-release.key` (operator machine only); public half committed at `tools/release/pokox-release.pub` |
| **Android upload keystore** (`app-release.apk` signing) | RSA 2048 keypair, alias `poko`, validity 10,000 days; cert SHA-256 `13:3F:18:98:DD:8D:C5:F7:12:A3:E0:C1:2A:81:FD:71:46:EB:C4:E1:9A:DE:96:9F:69:2A:AC:D1:52:A1:07:E1` | `%USERPROFILE%\.poko-release\poko-upload.jks` (operator machine only); the certificate is extractable from the keystore but not committed |

## One-time bootstrap

1. `powershell -ExecutionPolicy Bypass -File tools\release\keygen.ps1` —
   generates the minisign keypair locally; commit the printed public key to
   `tools/release/pokox-release.pub` (replacing the placeholder — the signing
   script refuses to run against the placeholder), and back the secret key up
   offline. **Loss past the first signed release is unrecoverable.**
2. Set `POKO_RELEASE_SECRET` in the control-plane environment (any
   high-entropy string; it is run through a domain-separated SHA-256 to make
   the Ed25519 seed), then commit the anchor it derives:
   `POKO_RELEASE_SECRET=... node tools/release/derive-anchor.mjs` →
   `third_party/ed25519/poko_release_anchor.h`.
3. Generate the Android upload keystore once, on the operator machine (same
   `%USERPROFILE%\.poko-release\` home as the minisign key, so one offline-backup
   habit covers both trust anchors). Requires a JDK on PATH (generated with the
   JDK 21 `keytool`):

   ```bat
   keytool -genkeypair -v -keystore "%USERPROFILE%\.poko-release\poko-upload.jks" ^
     -alias poko -keyalg RSA -keysize 2048 -validity 10000
   ```

   Distinguished name: common name `PokoX Android upload key`, org `PokoX`.
   `keytool` requires a password of at least 6 characters (the empty-passphrase
   option is unavailable); use a generated random password and store it, with
   the keystore path and alias, in `client/android/keystore.properties`
   (gitignored) — or export the same names as environment variables:

   ```properties
   POKO_RELEASE_KEYSTORE_PATH=C:/Users/<you>/.poko-release/poko-upload.jks
   POKO_RELEASE_KEYSTORE_PASSWORD=<generated random password>
   POKO_RELEASE_KEY_ALIAS=poko
   ```

   Use forward slashes in `POKO_RELEASE_KEYSTORE_PATH`:
   `java.util.Properties` strips backslashes as escape characters, so a
   backslash path silently fails the `File(...).exists()` check in
   `app/build.gradle.kts` and the build emits an unsigned APK with no warning.

   `POKO_RELEASE_KEY_PASSWORD` is optional and falls back to the store
   password. The password lives only in the operator-side properties file and
   the offline backup — never in git, logs, or CI. Verify the key material:
   `keytool -list -v -keystore "%USERPROFILE%\.poko-release\poko-upload.jks" -alias poko`
   must show a `PrivateKeyEntry` for alias `poko` with the SHA-256 fingerprint
   from the table above. **Back the keystore up offline with the minisign key —
   loss past the first signed release is unrecoverable.**

## Cutting a release

1. Push a `v*` tag (or run the **Release cut** workflow manually,
   `.github/workflows/release.yml`). CI builds the Windows ZIP in **Release**
   mode via the existing CPack config, enforces the package content gate, and
   attaches `PokoX-Win64.zip` + `SHA256SUMS` to the release.
2. Sign on the operator machine:
   `powershell -ExecutionPolicy Bypass -File tools\release\sign-release.ps1
   [-ReleaseTag <tag>]`
   The script downloads the artifacts, verifies the ZIP against SHA256SUMS,
   signs with the local minisign key, **self-checks the signature against the
   committed public key**, uploads `PokoX-Win64.zip.minisig` to the release,
   and prints the env values below.
3. Set wherever the portal runs:
   `POKOX_WIN64_SHA256` (from SHA256SUMS) and `POKOX_WIN64_SIGNATURE` (the
   base64 minisign signature). The download page displays both with
   `minisign -V` verification instructions.

## Cutting a signed Android APK

With the keystore bootstrapped and `client/android/keystore.properties` in
place on the operator machine (Gradle picks it up automatically; without it
the release build stays unsigned):

1. Build: `cd client/android && gradlew --no-daemon clean assembleRelease`
   → `app/build/outputs/apk/release/app-release.apk`.
2. Verify it is actually signed before installing — an unsigned APK failing
   late on-device wastes a build cycle:
   `apksigner verify --print-certs app/build/outputs/apk/release/app-release.apk`
   must show the `poko` certificate with the SHA-256 fingerprint from the
   table above (the laptop's `build-tools/35.0.0` ships `apksigner` if it is
   not on PATH).
3. Smoke it on the connected device, per the Join smoke topology
   (`adb reverse`, laptop-hosted server on port 7778, laptop-minted Firebase
   token):

   ```sh
   python tools/android/smoke.py --apk app/build/outputs/apk/release/app-release.apk \
     --join --endpoint ws://127.0.0.1:7778 --token <jwt>
   ```

   All checks must pass, including `joined session=`. If installation fails
   with a signature mismatch, uninstall the debug build first.

   Troubleshooting: if the build produces `app-release-unsigned.apk` instead
   of `app-release.apk`, Gradle did not pick up the keystore — check first
   that `POKO_RELEASE_KEYSTORE_PATH` in `keystore.properties` uses forward
   slashes (see the bootstrap note above), then the path itself and the
   property names.

The signed APK is a local operator artifact, exactly like the signed Windows
ZIP — record the smoke output and fingerprint, commit no bytes.

## Rotation

- **`POKO_RELEASE_SECRET`** (release records): generate a new secret, run
  `tools/release/derive-anchor.mjs`, commit the new
  `poko_release_anchor.h`, **re-publish every live release** (the stored
  `developer_sig` regenerates under the new key on each publish), and ship a
  client update carrying the new anchor — clients verify with the key baked
  into their own build, so old builds keep trusting old signatures until they
  update.
- **minisign artifact key**: run `keygen.ps1` with a fresh directory, commit
  the new `pokox-release.pub`, re-sign the current release, and keep the old
  public key documented alongside so previously distributed archives stay
  verifiable.
- **Android upload keystore**: rotate the password, not the key. A new
  keystore means a new certificate, which means a new app identity — after
  publishing, only Play's key-reset flow can migrate it, so for the common
  case just regenerate the password (`keytool -storepasswd`), update
  `keystore.properties`, and refresh the offline backup. Only reach for a new
  keystore via Play's key reset when the old one is actually compromised or
  lost.

## Provenance

The client's Ed25519 verifier is a trimmed, public-domain TweetNaCl subset
under `third_party/ed25519/` (see its README) — verification-only, with
RFC 8032 known-answer tests in ctest.
