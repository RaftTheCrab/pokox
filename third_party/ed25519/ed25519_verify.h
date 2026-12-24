// PokoX verify-only Ed25519 — public wrapper over the vendored TweetNaCl
// subset (tweetnacl_verify.c). See that file for provenance. Verification
// only: nothing in this directory can create a signature, so the audit
// surface the client ships is a verification equation plus SHA-512.
//
// Used by the client's SceneDelivery (release-record `developer_sig`
// verification at Join) and the Studio publish CLI (publish receipt
// verification), both anchoring to the committed trust anchor in
// poko_release_anchor.h.
#ifndef POKOX_THIRD_PARTY_ED25519_VERIFY_H
#define POKOX_THIRD_PARTY_ED25519_VERIFY_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Returns 1 iff `sig` (64 bytes, little-endian Ed25519 wire format) is a
// valid signature over msg[0..msg_len) for the 32-byte public key `pk`.
// Returns 0 on any failure (malformed point, wrong signature, allocation
// failure); no branch on secret data exists — there is none.
int pokox_ed25519_verify(const unsigned char *sig, const unsigned char *msg,
                         unsigned long long msg_len, const unsigned char *pk);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // POKOX_THIRD_PARTY_ED25519_VERIFY_H
