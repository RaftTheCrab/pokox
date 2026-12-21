# tools/release — signed, verifiable releases (P6 D4)

The release chain has two independent Ed25519 keys and one workflow. CI never
holds a private signing key; the private material never leaves the operator's
machine.

## The pieces

| What | Key | Where the private half lives |
|---|---|---|
| **Release records** (`developer_sig` on `/v1/games/:w/manifest`) | Ed25519 seed derived from `POKO_RELEASE_SECRET` (domain-separated SHA-256; `backend/workers/control/src/release-sig.ts`) | The control-plane environment (operator-held secret); the public half is committed at `third_party/ed25519/poko_release_anchor.h` and baked into the client + Studio CLI |
| **Release artifacts** (`PokoX-Win64.zip.minisig`) | minisign-format keypair | `%USERPROFILE%\.poko-release\pokox-release.key` (operator machine only); public half committed at `tools/release/pokox-release.pub` |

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

## Provenance

The client's Ed25519 verifier is a trimmed, public-domain TweetNaCl subset
under `third_party/ed25519/` (see its README) — verification-only, with
RFC 8032 known-answer tests in ctest.
