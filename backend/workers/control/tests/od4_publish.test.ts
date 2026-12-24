// OD-4 P5 D3 — contract tests for the honest publish path: the registry
// rejects a publish whose bundle chunk is missing or substituted (zero
// registry writes), the release-record signature verifies over
// word_key + manifest_cid and fails on tamper, and the asset manifest (mesh
// key -> CID) joins the release row and is served by the manifest route —
// by game_id and by live word.
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { releasePublicKeyRaw, verifyReleaseSignature } from '../src/release-sig.ts';
import { stubGoogleCerts } from './support/firebase_test_tokens.ts';

const SCHEMA_DIR = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');

async function boot() {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-od4-d3-'));
  const ticketSecret = 'od4_d3_test_secret';
  // D4: an ephemeral release secret per boot — key material is generated
  // locally, never committed; verification uses the derived public key.
  const releaseSecret = randomBytes(32).toString('hex');
  const releasePubkey = releasePublicKeyRaw(releaseSecret);
  const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const r2Dir = join(tempRoot, 'r2');
  const { server, db } = createControlPlaneServer({ r2Dir, d1SchemaDir: SCHEMA_DIR, ticketSecret, releaseSecret });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;
  const teardown = () => {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  };
  return { baseUrl, db, r2Dir, serviceHeaders, teardown, ticketSecret, releaseSecret, releasePubkey };
}

async function putChunk(baseUrl: string, headers: Record<string, string>, bytes: string | Uint8Array): Promise<string> {
  const cid = createHash('sha256').update(bytes).digest('hex');
  const put = await fetch(`${baseUrl}/v1/chunks/${cid}`, { method: 'PUT', headers, body: bytes });
  assert.equal(put.status, 201);
  return cid;
}

const PUBLISH_HEADERS = (headers: Record<string, string>) => ({
  method: 'POST',
  headers,
});

test('publish of a never-PUT CID is refused with a mapped error and zero registry writes', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const cid = createHash('sha256').update('never_uploaded').digest('hex');
    const res = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({ game_id: 'd3-game', developer_id: 'd3-dev', word: 'D3Word', manifest_cid: cid, pkb_hash: 'h' }),
    });
    assert.equal(res.status, 409);
    const body = (await res.json()) as { error: string };
    assert.equal(body.error, 'chunk_not_found');

    // Store-not-called: neither the games row nor the release row exists.
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number }).n, 0);
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM releases').get() as { n: number }).n, 0);
  } finally {
    teardown();
  }
});

test('publish whose stored chunk bytes no longer hash to the CID is refused before any write', async () => {
  const { baseUrl, db, r2Dir, serviceHeaders, teardown } = await boot();
  try {
    const cid = await putChunk(baseUrl, serviceHeaders, 'D3_BUNDLE_BYTES');
    // Substitute the stored bytes behind the server's back — disk corruption
    // or a hostile process; PUT itself can never create this state.
    writeFileSync(join(r2Dir, `${cid}.chunk`), Buffer.from('tampered bytes'));

    const res = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({ game_id: 'd3-tamper', developer_id: 'd3-dev', word: 'D3Tamper', manifest_cid: cid, pkb_hash: 'h' }),
    });
    assert.equal(res.status, 409);
    assert.equal(((await res.json()) as { error: string }).error, 'chunk_not_found');
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number }).n, 0);
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM releases').get() as { n: number }).n, 0);
  } finally {
    teardown();
  }
});

test('an asset manifest naming a missing or malformed chunk is refused with zero writes', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const bundleCid = await putChunk(baseUrl, serviceHeaders, 'D3_BUNDLE');
    const goodMesh = await putChunk(baseUrl, serviceHeaders, 'D3_MESH_OK');

    // Missing chunk.
    const missingCid = createHash('sha256').update('never_uploaded_mesh').digest('hex');
    const missing = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({
        game_id: 'd3-manifest',
        developer_id: 'd3-dev',
        word: 'D3Missing',
        manifest_cid: bundleCid,
        pkb_hash: 'h',
        asset_manifest: { rock: goodMesh, tree: missingCid },
      }),
    });
    assert.equal(missing.status, 409);
    assert.deepEqual((await missing.json()) as { error: string; key: string }, { error: 'chunk_not_found', key: 'tree' });

    // Malformed mapping: a CID-shaped value that is not 64-hex.
    const malformed = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({
        game_id: 'd3-manifest',
        developer_id: 'd3-dev',
        word: 'D3BadKey',
        manifest_cid: bundleCid,
        pkb_hash: 'h',
        asset_manifest: { rock: 'not-a-cid' },
      }),
    });
    assert.equal(malformed.status, 400);
    assert.equal(((await malformed.json()) as { error: string }).error, 'invalid_asset_manifest');

    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number }).n, 0);
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM releases').get() as { n: number }).n, 0);
  } finally {
    teardown();
  }
});

test('an honest publish stores the release record, and its signature verifies over word_key + manifest_cid', async () => {
  const { baseUrl, db, serviceHeaders, teardown, releasePubkey, releaseSecret } = await boot();
  try {
    const bundleCid = await putChunk(baseUrl, serviceHeaders, 'D3_BUNDLE_BYTES_OK');
    const rockCid = await putChunk(baseUrl, serviceHeaders, 'D3_ROCK_PMES');
    const treeCid = await putChunk(baseUrl, serviceHeaders, 'D3_TREE_PMES');

    const pub = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({
        game_id: 'd3-ok',
        developer_id: 'd3-dev',
        word: 'D3Live',
        manifest_cid: bundleCid,
        pkb_hash: 'h',
        asset_manifest: { rock: rockCid, tree: treeCid },
      }),
    });
    assert.equal(pub.status, 201);

    // The manifest route serves the record by live word…
    const byWord = await fetch(`${baseUrl}/v1/games/D3Live/manifest`);
    assert.equal(byWord.status, 200);
    const record = (await byWord.json()) as {
      manifest_cid: string;
      word_key: string;
      developer_sig: string;
      asset_manifest: Record<string, string> | null;
    };
    assert.equal(record.manifest_cid, bundleCid);
    assert.deepEqual(record.asset_manifest, { rock: rockCid, tree: treeCid });

    // …and by game_id — the same record.
    const byId = await fetch(`${baseUrl}/v1/games/d3-ok/manifest`);
    assert.equal(byId.status, 200);
    assert.deepEqual((await byId.json()) as unknown, record);

    // D4: developer_sig is an Ed25519 signature (64 bytes, hex) over
    // word_key + manifest_cid — verifiable against the public key alone.
    const sig = Buffer.from(record.developer_sig, 'hex');
    assert.equal(sig.length, 64);
    const wordKey = Buffer.from(record.word_key, 'hex');
    assert.ok(verifyReleaseSignature(releasePubkey, sig, wordKey, bundleCid));

    // …and tampering with any signed field fails verification.
    const tamperedKey = Buffer.from(wordKey);
    tamperedKey[0] ^= 0xff;
    assert.ok(!verifyReleaseSignature(releasePubkey, sig, tamperedKey, bundleCid));
    assert.ok(!verifyReleaseSignature(releasePubkey, sig, wordKey, 'f'.repeat(64)));
    const tamperedSig = Buffer.from(sig);
    tamperedSig[0] ^= 0xff;
    assert.ok(!verifyReleaseSignature(releasePubkey, tamperedSig, wordKey, bundleCid));

    // The release row carries the manifest; a different release key (a
    // different POKO_RELEASE_SECRET) never verifies.
    const row = db
      .prepare('SELECT asset_manifest, developer_sig FROM releases WHERE game_id = ?')
      .get('d3-ok') as { asset_manifest: string; developer_sig: Buffer };
    assert.deepEqual(JSON.parse(row.asset_manifest), { rock: rockCid, tree: treeCid });
    const otherPubkey = releasePublicKeyRaw(`${releaseSecret} rotated`);
    assert.ok(!verifyReleaseSignature(otherPubkey, sig, wordKey, bundleCid));
  } finally {
    teardown();
  }
});

test('the full publish path feeds the catalog a player browses; a publish without a manifest keeps asset_manifest null', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const bareCid = await putChunk(baseUrl, serviceHeaders, 'D3_BARE');
    const bare = await fetch(`${baseUrl}/v1/publish`, {
      ...PUBLISH_HEADERS(serviceHeaders),
      body: JSON.stringify({ game_id: 'd3-bare', developer_id: 'd3-dev', word: 'D3Bare', manifest_cid: bareCid, pkb_hash: 'h' }),
    });
    assert.equal(bare.status, 201);

    const record = (await (await fetch(`${baseUrl}/v1/games/d3-bare/manifest`)).json()) as {
      asset_manifest: Record<string, string> | null;
    };
    assert.equal(record.asset_manifest, null);

    // Portal browse reads GET /v1/catalog; the published game is listed.
    const cat = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(cat.status, 200);
    const { games } = (await cat.json()) as { games: Array<{ game_id: string; live_word: string }> };
    assert.equal(games.length, 1);
    assert.equal(games[0].game_id, 'd3-bare');
    assert.equal(games[0].live_word, 'D3Bare');
  } finally {
    teardown();
  }
});
