#!/usr/bin/env node
// Derive the release-record trust anchor from POKO_RELEASE_SECRET.
//
// Reads the secret from the environment ONLY — it is never an argument,
// never printed, never written. Output is the derived Ed25519 PUBLIC key
// (safe, committed material) plus the ready-to-commit anchor header.
//
//   POKO_RELEASE_SECRET=... node tools/release/derive-anchor.mjs
//
// The derivation must stay byte-identical to backend/workers/control/src/
// release-sig.ts `releaseSigningSeed` (domain-separated SHA-256 → ed25519
// seed). After rotating the secret: run this, commit the new
// third_party/ed25519/poko_release_anchor.h, and re-publish every live
// release (their stored signatures are re-generated under the new key).
// Clients built against the old anchor keep verifying old signatures — see
// the rotation runbook (docs/plan/14-v1-release-and-ops-runbook.md).

import { createHash, createPrivateKey, createPublicKey } from 'node:crypto';

const secret = process.env.POKO_RELEASE_SECRET ?? '';
if (!secret.trim()) {
  console.error('error: set POKO_RELEASE_SECRET in the environment (never pass it as an argument)');
  process.exit(2);
}

// Must match release-sig.ts:releaseSigningSeed.
const seed = createHash('sha256')
  .update('pokox-release-record v1 ed25519 seed\n')
  .update(secret)
  .digest();

// 32-byte seed → PKCS#8 DER → Ed25519 private key → SPKI DER → raw public.
const pkcs8 = Buffer.concat([
  Buffer.from('302e020100300506032b657004220420', 'hex'),
  seed,
]);
const priv = createPrivateKey({ key: pkcs8, format: 'der', type: 'pkcs8' });
const spki = createPublicKey(priv).export({ format: 'der', type: 'spki' });
const rawPub = spki.subarray(spki.length - 32); // last 32 bytes of the SPKI blob
const hex = rawPub.toString('hex');

console.log('release public key (raw, hex):');
console.log(hex);
console.log('');
console.log('commit this as third_party/ed25519/poko_release_anchor.h:');
console.log('');
console.log('#define POKO_RELEASE_PUBKEY_HEX \\');
console.log(`  "${hex}"`);
