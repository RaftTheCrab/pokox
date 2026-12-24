import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash, randomBytes } from 'node:crypto';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import {
  makeFirebaseToken,
  stubGoogleCerts,
  TEST_KID,
  TEST_PROJECT_ID,
  testPublicKeyPem,
} from './support/firebase_test_tokens.ts';

// The live e2e drives the compiled host binaries (build-msvc/*.exe by
// default — the Windows MSVC build tree). POKOX_E2E_BIN_DIR overrides the
// directory, so any platform with an OpenSSL build tree can run the live
// flow; on a machine with no binaries it skips instead of failing.
const binDir = process.env.POKOX_E2E_BIN_DIR ?? join(process.cwd(), 'build-msvc');
const findBinary = (base: string) => {
  for (const name of [`${base}.exe`, base]) {
    const p = join(binDir, name);
    if (existsSync(p)) return p;
  }
  return join(binDir, `${base}.exe`);
};
const hostExe = findBinary('pokox_host');
test('Live E2E: Control Plane + pokox_host + pokox_e2e_probe + pokox_client',
    { skip: existsSync(hostExe) ? false : `requires a native build tree with pokox_host in ${binDir}` },
    async () => {
  const restoreCerts = stubGoogleCerts();
  const probeExe = findBinary('pokox_e2e_probe');
  const clientExe = findBinary('pokox_client');
  assert.ok(existsSync(hostExe), `missing ${hostExe}`);
  assert.ok(existsSync(probeExe), `missing ${probeExe}`);
  assert.ok(existsSync(clientExe), `missing ${clientExe}`);

  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-e2e-'));
  // OD-1: the spawned host verifies SIGNIN tokens itself, so it gets the test
  // issuer's public key as a --firebase-certs file — the same keypair
  // makeFirebaseToken signs with.
  const certsPath = join(tempRoot, 'firebase-certs.json');
  writeFileSync(certsPath, JSON.stringify({ [TEST_KID]: testPublicKeyPem() }));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const ticketSecret = 'e2e_secret';
  const serviceHeaders = { 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  // OD-2 D1: the probe and client bootstrap with a verified identity — the
  // test mints one from the repo's published test keypair (same issuer the
  // host e2e feeds via --firebase-certs).
  const fbToken = makeFirebaseToken({ sub: 'fb-e2e-probe' });
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret,
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const ctrlPort = addr.port;
  const baseUrl = `http://127.0.0.1:${ctrlPort}`;

  // Publish the game that pokox_host's built-in demo schema serves ('demo-game' or whatever host reports)
  let hostProc: ReturnType<typeof spawn> | undefined;
  try {
    hostProc = spawn(
      hostExe,
      [
        '--port', '17777',
        '--ws-port', '17778',
        '--control-host', '127.0.0.1',
        '--control-port', String(ctrlPort),
        '--slot-id', 'slot_e2e_1',
        '--secret', 'e2e_secret',
        '--firebase-project', TEST_PROJECT_ID,
        '--firebase-certs', certsPath,
      ],
      { stdio: ['ignore', 'pipe', 'pipe'] },
    );

    const gameId = await new Promise<string>((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('pokox_host startup timeout')), 8000);
      let out = '';
      hostProc!.stdout!.on('data', (chunk) => {
        out += chunk.toString('utf8');
        const m = out.match(/pokox host: game=([^\s]+)/);
        const reg = out.includes('control-plane registration');
        if (m && reg) {
          clearTimeout(timer);
          resolve(m[1]);
        }
      });
      hostProc!.on('exit', (code) => {
        clearTimeout(timer);
        reject(new Error(`pokox_host exited early with ${code}: ${out}`));
      });
    });

    const cid = createHash('sha256').update('E2E_PKX').digest('hex');
    // D3: publish verifies the stored chunk, so PUT the bundle bytes first.
    await fetch(`${baseUrl}/v1/chunks/${cid}`, {
      method: 'PUT',
      headers: { 'x-pokox-service-token': deriveServiceToken(ticketSecret) },
      body: 'E2E_PKX',
    });
    const pubRes = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        game_id: gameId,
        developer_id: 'dev_e2e',
        word: 'publish',
        manifest_cid: cid,
        pkb_hash: 'e2e_pkb',
      }),
    });
    assert.equal(pubRes.status, 201);

    // OD-3 D2 made slots/register reject unknown games, so the host's startup
    // registration defers (the game row did not exist yet); its 20 s heartbeat
    // retries. The harness plays the portal: it waits for a ready slot by
    // matchmaking — which also mints the launch ticket the handle leg stores.
    // The word key is resolved for the host's own game — the server signs the
    // caller's word_key unchecked, so a mismatched pair would mint a ticket
    // bound to the wrong version.
    const hostWordKey = ((await (await fetch(`${baseUrl}/v1/catalog`)).json()) as {
      games: Array<{ game_id: string; word_key: string }>;
    }).games.find((g) => g.game_id === gameId)?.word_key;
    assert.ok(hostWordKey, 'host game missing from catalog');
    const ticketUrl = `${baseUrl}/v1/matchmake`;
    const matchmake = async () =>
      fetch(ticketUrl, {
        method: 'POST',
        headers: { 'content-type': 'application/json', ...serviceHeaders },
        body: JSON.stringify({ game_id: gameId, word_key: hostWordKey }),
      });
    let mmRes = await matchmake();
    // The slot lands with the host's first 20 s heartbeat; poll slowly — the
    // match tier caps one identity at 20 requests/60 s — and ride out 429s.
    for (let waited = 0; (mmRes.status === 503 || mmRes.status === 429) && waited < 45_000; waited += 4000) {
      await new Promise((r) => setTimeout(r, 4000));
      mmRes = await matchmake();
    }
    assert.equal(mmRes.status, 200, 'matchmake never found a ready slot');

    // Runs a compiled e2e binary and returns its stdout; a nonzero exit or
    // an 8 s hang fails the test with the binary's stderr.
    const runProc = (exe: string, args: string[], label: string) =>
      new Promise<string>((resolve, reject) => {
        const p = spawn(exe, args, { stdio: ['ignore', 'pipe', 'pipe'] });
        let stdout = '';
        let stderr = '';
        const timer = setTimeout(() => {
          p.kill();
          reject(new Error(`${label} timeout: ${stderr}`));
        }, 8000);
        p.stdout!.on('data', (d) => { stdout += d.toString('utf8'); });
        p.stderr!.on('data', (d) => { stderr += d.toString('utf8'); });
        p.on('exit', (code) => {
          clearTimeout(timer);
          if (code === 0) resolve(stdout);
          else reject(new Error(`${label} exited ${code}: ${stderr}`));
        });
      });

    const probeOut = await runProc(
      probeExe,
      ['--control-port', String(ctrlPort), '--fb-token', fbToken],
      'pokox_e2e_probe',
    );
    assert.match(probeOut, /E2E_OK/);

    const clientOut = await runProc(
      clientExe,
      ['--control-port', String(ctrlPort), '--handle', 'Mysti', '--ticks', '3', '--fb-token', fbToken],
      'pokox_client',
    );
    assert.match(clientOut, /POKOX_CLIENT_OK mode=online/);

    // OD-3 D3 handle legs. A second catalog game is published newer than the
    // host's (catalog reads created_at DESC), so games[0] is NOT the clicked
    // game and the probe's not-games[0] assertion is non-vacuous.
    await new Promise((r) => setTimeout(r, 1100)); // created_at is second-resolution
    const secondCid = createHash('sha256').update('E2E_PKX_2').digest('hex');
    await fetch(`${baseUrl}/v1/chunks/${secondCid}`, {
      method: 'PUT',
      headers: { 'x-pokox-service-token': deriveServiceToken(ticketSecret) },
      body: 'E2E_PKX_2',
    });
    const secondRes = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        game_id: 'game_e2e_second',
        developer_id: 'dev_e2e',
        word: 'e2e-second',
        manifest_cid: secondCid,
        pkb_hash: 'e2e_pkb_2',
      }),
    });
    assert.equal(secondRes.status, 201);
    const catalog = (await (await fetch(`${baseUrl}/v1/catalog`)).json()) as { games: Array<{ game_id: string }> };
    assert.equal(catalog.games[0].game_id, 'game_e2e_second', 'second game must be games[0]');

    // The portal's mint: matchmake the clicked game, store the ticket under a
    // single-use handle bound to the player's Firebase uid, hand over the
    // handle. Minted fresh per leg — exchange consumes the entry.
    const mintHandle = async () => {
      const mm = await matchmake();
      assert.equal(mm.status, 200, 'handle-leg matchmake failed');
      const ticket = (await mm.json()) as Record<string, unknown>;
      const handle = randomBytes(32).toString('hex');
      const store = await fetch(`${baseUrl}/v1/tickets/store`, {
        method: 'POST',
        headers: { 'content-type': 'application/json', ...serviceHeaders },
        body: JSON.stringify({ handle, word: 'publish', portal_uid: 'fb-e2e-probe', ticket }),
      });
      assert.equal(store.status, 201);
      return handle;
    };

    // Probe handle leg: exchange + the not-games[0] assertion + single-use.
    const probeHandleOut = await runProc(
      probeExe,
      [
        '--control-port', String(ctrlPort),
        '--fb-token', fbToken,
        '--word', 'publish',
        '--handle', await mintHandle(),
        '--ticket-secret', ticketSecret,
      ],
      'pokox_e2e_probe (handle leg)',
    );
    assert.ok(
      probeHandleOut.includes(`E2E_OK game=${gameId}`),
      `probe handle leg joined the wrong game: ${probeHandleOut}`,
    );

    // Client handle leg: the example client takes the deep link itself.
    const clientHandleOut = await runProc(
      clientExe,
      [
        '--control-port', String(ctrlPort),
        '--handle', 'Mysti',
        '--ticks', '3',
        '--fb-token', fbToken,
        '--play-link', `pokox://play/publish?handle=${await mintHandle()}`,
        '--ticket-secret', ticketSecret,
      ],
      'pokox_client (handle leg)',
    );
    assert.ok(
      clientHandleOut.includes(`POKOX_CLIENT_OK mode=online game=${gameId}`),
      `client handle leg joined the wrong game: ${clientHandleOut}`,
    );
  } finally {
    hostProc?.kill();
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  }
});

// D3 (OD-4 P5): the publish path e2e — publish the repo's fixture scene
// through the real routes (chunk PUTs, asset manifest, registry row), then
// run the compiled scene-delivery probe against it: fetch the release record
// by word, hash-verify every chunk, start the session from the verified
// bytes, and prove the delivered scene is byte- and state-identical to the
// same scene loaded from a local file. Skips without a build tree, like the
// live e2e above.
test('Live E2E: publish the fixture scene, then the probe fetches, verifies and starts it',
    { skip: existsSync(findBinary('pokox_scene_delivery_probe')) ? false : `requires a native build tree with pokox_scene_delivery_probe in ${binDir}` },
    async () => {
  const restoreCerts = stubGoogleCerts();
  const probeExe = findBinary('pokox_scene_delivery_probe');
  assert.ok(existsSync(probeExe), `missing ${probeExe}`);

  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-e2e-scene-'));
  const ticketSecret = 'e2e_secret';
  const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret,
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;

  const putChunk = async (bytes: Buffer): Promise<string> => {
    const cid = createHash('sha256').update(bytes).digest('hex');
    const res = await fetch(`${baseUrl}/v1/chunks/${cid}`, { method: 'PUT', headers: serviceHeaders, body: bytes });
    assert.equal(res.status, 201);
    return cid;
  };

  try {
    const sceneDir = join(process.cwd(), 'engine', 'render', 'tests', 'fixtures', 'scene');
    const pkxBytes = readFileSync(join(sceneDir, 'two_meshes.pkx'));
    const rockBytes = readFileSync(join(sceneDir, 'rock.pmes'));
    const treeBytes = readFileSync(join(sceneDir, 'tree.pmes'));
    const pkxCid = await putChunk(pkxBytes);
    const rockCid = await putChunk(rockBytes);
    const treeCid = await putChunk(treeBytes);

    const pub = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({
        game_id: 'd3-scene-e2e',
        developer_id: 'operator',
        word: 'SceneE2E',
        manifest_cid: pkxCid,
        pkb_hash: 'e2e_scene_pkb',
        asset_manifest: { rock: rockCid, tree: treeCid },
      }),
    });
    assert.equal(pub.status, 201);

    const cacheDir = join(tempRoot, 'cache');
    const probeOut = await new Promise<string>((resolve, reject) => {
      let out = '';
      const proc = spawn(probeExe, [
        '--control-host', '127.0.0.1',
        '--control-port', String(addr.port),
        '--word', 'SceneE2E',
        '--cache-dir', cacheDir,
        '--reference-pkx', join(sceneDir, 'two_meshes.pkx'),
      ]);
      proc.stdout.on('data', (d) => { out += d; });
      proc.stderr.on('data', (d) => { out += d; });
      proc.on('exit', (code) => {
        if (code === 0) resolve(out);
        else reject(new Error(`probe exited ${code}: ${out}`));
      });
    });
    assert.match(probeOut, /POKO_SCENE_DELIVERY_OK entities=3 /);
    assert.match(probeOut, /POKO_SCENE_DELIVERY_STATE bytes_match=1 state_match=1/);
  } finally {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  }
});
