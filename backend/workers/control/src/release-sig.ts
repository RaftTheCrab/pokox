// PokoX release-record signature — D4 (OD-5).
//
// `developer_sig` was an HMAC keyed by a ticket-secret-derived registry
// secret: anyone holding the shared ticket secret could forge release
// records, and only the publish CLI ever verified it. It is now an
// **Ed25519 signature** under POKO_RELEASE_SECRET — a secret independent of
// the ticket secret — so a compromised ticket secret no longer forges
// releases and vice versa. The public half is committed
// (third_party/ed25519/poko_release_anchor.h) and baked into the client and
// the publish CLI as the trust anchor: both verify before trusting any
// manifest bytes. `registry_sig` (the registry's own attestation) remains an
// HMAC under the ticket secret — unchanged by design.
//
// Signed text: word_key bytes + "man:" + manifest_cid (hex), exactly as
// before — only the key and the algorithm changed.
//
// Key derivation: POKO_RELEASE_SECRET may be any high-entropy string; the
// Ed25519 seed is its domain-separated SHA-256 ("pokox-release-record v1
// ed25519 seed\n" + secret), so ticket-secret and release-record keys never
// share material even when the operator sets the same string by accident.
// Rotation: generate a new secret, run tools/release/derive-anchor.mjs,
// commit the new anchor, re-publish live releases, ship a client update —
// see docs/plan/14-v1-release-and-ops-runbook.md.
//
// The secret value is operator-held. Tests generate ephemeral secrets and
// verify against the derived public key — no key material is committed.

import {
  createHash,
  createPrivateKey,
  createPublicKey,
  sign as nodeSign,
  verify as nodeVerify,
  timingSafeEqual,
} from 'node:crypto';

const ED25519_PKCS8_PREFIX = Buffer.from('302e020100300506032b657004220420', 'hex');
const ED25519_SPKI_SUFFIX_BYTES = 32;  // raw public key trails the SPKI blob
const RELEASE_SEED_DOMAIN = 'pokox-release-record v1 ed25519 seed\n';

/** The 32-byte Ed25519 seed, domain-separated from the release secret. */
export function releaseSigningSeed(releaseSecret: string): Buffer {
  return createHash('sha256')
    .update(RELEASE_SEED_DOMAIN)
    .update(releaseSecret)
    .digest();
}

/** The Ed25519 private key object for the release secret. */
export function releasePrivateKey(releaseSecret: string): ReturnType<typeof createPrivateKey> {
  return createPrivateKey({
    key: Buffer.concat([ED25519_PKCS8_PREFIX, releaseSigningSeed(releaseSecret)]),
    format: 'der',
    type: 'pkcs8',
  });
}

/** The raw 32-byte Ed25519 public key the client bakes in as its anchor. */
export function releasePublicKeyRaw(releaseSecret: string): Buffer {
  const spki = createPublicKey(releasePrivateKey(releaseSecret)).export({
    format: 'der',
    type: 'spki',
  });
  return Buffer.from(spki.subarray(spki.length - ED25519_SPKI_SUFFIX_BYTES));
}

/** Ed25519 signature (64 bytes) over word_key + "man:" + manifest_cid. */
export function signReleaseRecord(
  releaseSecret: string,
  wordKey: Buffer,
  manifestCid: string,
): Buffer {
  return Buffer.from(
    nodeSign(
      null,
      Buffer.concat([wordKey, Buffer.from(`man:${manifestCid}`, 'utf8')]),
      releasePrivateKey(releaseSecret),
    ),
  );
}

/** Verify a release-record signature against the raw public key anchor. */
export function verifyReleaseSignature(
  publicKeyRaw: Buffer,
  signature: Buffer,
  wordKey: Buffer,
  manifestCid: string,
): boolean {
  if (publicKeyRaw.length !== ED25519_SPKI_SUFFIX_BYTES) return false;
  if (signature.length !== 64) return false;
  return nodeVerify(
    null,
    Buffer.concat([wordKey, Buffer.from(`man:${manifestCid}`, 'utf8')]),
    createPublicKey({
      key: Buffer.concat([
        Buffer.from('302a300506032b6570032100', 'hex'),
        publicKeyRaw,
      ]),
      format: 'der',
      type: 'spki',
    }),
    signature,
  );
}
