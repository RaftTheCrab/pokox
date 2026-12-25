# PokoX Android shell

Kotlin/Compose shell over the shared C++ client runtime, packaged through the
NDK (P6 D6).

## Build

```sh
./gradlew assembleDebug        # debug APK (signed with the debug key)
./gradlew testDebugUnitTest    # JVM unit tests for the wire codecs
```

The wrapper (Gradle 8.9) and dependency lockfiles (`app/gradle.lockfile`) are
committed — do not build with a local Gradle distribution. Regenerate locks
after a dependency change with `./gradlew :app:dependencies --write-locks` and
commit the lockfile.

The native engine library `libpoko_client.so` is built from
`native/CMakeLists.txt` via Gradle's `externalNativeBuild` (NDK r27, pinned in
`app/build.gradle.kts`), compiling the JNI bridge plus the studio UI-document
runtime, poko_json, and the Mute lexer/parser. CI asserts its presence in the
APK (`.github/workflows/pr.yml`, `android-gradle` job).

## Release signing (operator only)

Release signing material never leaves the operator machine and is never
committed:

1. Create the keystore once (back it up off-repo — loss past first
   distribution is unrecoverable):

   ```sh
   keytool -genkeypair -v -keystore poko-release.jks -alias poko \
     -keyalg RSA -keysize 2048 -validity 10950
   ```

2. Either write `client/android/keystore.properties` (gitignored):

   ```properties
   POKO_RELEASE_KEYSTORE_PATH=/absolute/path/poko-release.jks
   POKO_RELEASE_KEYSTORE_PASSWORD=...
   POKO_RELEASE_KEY_ALIAS=poko
   POKO_RELEASE_KEY_PASSWORD=...
   ```

   or export the same names as environment variables.

3. `./gradlew assembleRelease` then produces the signed APK. Without the
   keystore the release build stays unsigned — it is a local artifact, never a
   distributable.

   Full bootstrap, offline-backup, rotation, and signed-APK cut steps live in
   the operator runbook: `tools/release/README.md`, section
   "Android upload keystore" / "Cutting a signed Android APK".

## Reproducibility

CI builds the same commit twice (clean second build) and byte-compares the
APKs; the result is recorded in the job summary for the RC checklist. APK
entry timestamps are normalized by AGP; residual non-determinism sources
(native linker build IDs, Gradle cache state) are named in the summary when a
comparison does not match.
