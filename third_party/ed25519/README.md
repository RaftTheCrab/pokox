# vendored: ed25519 (verify-only)

Minimal Ed25519 **signature verification** for the PokoX client and Studio
CLI, which are dependency-free by design. Verification-only keeps the audit
surface small: no signing, key generation, or randomness is compiled in.

## Files

- `tweetnacl_verify.c` — a trimmed copy of **TweetNaCl**, version 20140407
  (http://tweetnacl.cr.yp.to/), in the **public domain** (Daniel J. Bernstein,
  Bernard van Gastel, Wesley Janssen, Tanja Lange, Peter Schwabe, Sjaak
  Smetsers). Fetched this session from the RIOT-OS import
  (`github.com/RIOT-OS/tweetnacl`, `tweetnacl.c`). Deleted upstream paths:
  `crypto_sign` (signing), `crypto_sign_keypair`, the curve25519
  scalarmult/box functions, the salsa20/stream, one-time-auth, and secretbox
  primitives, and the `randombytes` dependency. Kept: SHA-512
  (`pokox_tnacl_crypto_hash`), the field/group arithmetic, `unpackneg`, and
  `crypto_sign_open` — the Ed25519 verification equation — plus a small
  detached-verify wrapper `pokox_ed25519_verify` appended at the end.
  Exported upstream names are `#define`-prefixed to avoid collisions.
- `ed25519_verify.h` — the public wrapper (`pokox_ed25519_verify`).
- `poko_release_anchor.h` — **project trust anchor**: the Ed25519 public key
  whose private half (`POKO_RELEASE_SECRET`, operator-held) signs release
  records. Public material only. Regenerate with
  `tools/release/derive-anchor.mjs` after a key rotation.
- `tests/ed25519_verify_test.cpp` — known-answer tests (RFC 8032 §7.1 TEST
  1–3 vectors, tamper refusals, and a cross-check against a Node/OpenSSL
  OpenSSL-produced signature).

## Update procedure

Replace `tweetnacl_verify.c` from a fresh upstream copy and re-apply the same
trim (the header comment in the file lists exactly what was removed). The
known-answer tests are the regression gate.
