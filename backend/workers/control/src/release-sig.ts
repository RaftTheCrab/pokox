// OD-4 P5 D3 — the release-record signature.
//
// `developer_sig` used to be keyed by the plaintext developer id: a tag,
// not a signature. It is now an HMAC over `word_key + manifest_cid` keyed by
// a registry-held secret derived from the ticket secret (a domain-separated
// HMAC, so the ticket MAC and the release MAC never share a key). Whoever
// consumes a release record — the publish CLI checking its receipt, the
// portal re-verifying before it mints a launch handle — recomputes the HMAC
// and compares with timingSafeEqual.
//
// This is the delivery side of ADR 0001's condition 1 (a real signature on
// the release record), not an identity system: any service-token publisher
// can still publish, now under a verifiable record.

import { createHmac, timingSafeEqual } from 'node:crypto';

const RELEASE_SIG_DOMAIN = 'pokox-release-record v1';

/** The registry-held signing secret, derived from the shared ticket secret. */
export function releaseSigningKey(ticketSecret: string): string {
  return createHmac('sha256', ticketSecret).update(RELEASE_SIG_DOMAIN).digest('hex');
}

/** HMAC-SHA256 over word_key + manifest_cid, keyed by the registry secret. */
export function signReleaseRecord(
  ticketSecret: string,
  wordKey: Buffer,
  manifestCid: string,
): Buffer {
  return createHmac('sha256', releaseSigningKey(ticketSecret))
    .update(wordKey)
    .update('man:')
    .update(manifestCid, 'utf8')
    .digest();
}

/** Constant-time verification of a release-record signature. */
export function verifyReleaseSignature(
  ticketSecret: string,
  signature: Buffer,
  wordKey: Buffer,
  manifestCid: string,
): boolean {
  const expected = signReleaseRecord(ticketSecret, wordKey, manifestCid);
  if (signature.length !== expected.length) return false;
  return timingSafeEqual(signature, expected);
}
