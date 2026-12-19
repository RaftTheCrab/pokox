import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

// The live e2e drives the compiled Windows host binaries (build-msvc/*.exe);
// on any other machine it skips instead of failing — the Node CI job runs on
// Linux and must stay green.
const hostExe = join(process.cwd(), 'build-msvc', 'pokox_host.exe');
test('Live E2E: Control Plane + pokox_host + pokox_e2e_probe + pokox_client',
    { skip: existsSync(hostExe) ? false : 'requires a Windows MSVC build tree (build-msvc/*.exe)' },
    async () => {
  const restoreCerts = stubGoogleCerts();
  const probeExe = join(process.cwd(), 'build-msvc', 'pokox_e2e_probe.exe');
  const clientExe = join(process.cwd(), 'build-msvc', 'pokox_client.exe');
  assert.ok(existsSync(hostExe), `missing ${hostExe}`);
  assert.ok(existsSync(probeExe), `missing ${probeExe}`);
  assert.ok(existsSync(clientExe), `missing ${clientExe}`);

  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-e2e-'));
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

    const probeOut = await new Promise<string>((resolve, reject) => {
      const p = spawn(probeExe, ['--control-port', String(ctrlPort), '--fb-token', fbToken], {
        stdio: ['ignore', 'pipe', 'pipe'],
      });
      let stdout = '';
      let stderr = '';
      const timer = setTimeout(() => {
        p.kill();
        reject(new Error(`pokox_e2e_probe timeout: ${stderr}`));
      }, 8000);
      p.stdout!.on('data', (d) => { stdout += d.toString('utf8'); });
      p.stderr!.on('data', (d) => { stderr += d.toString('utf8'); });
      p.on('exit', (code) => {
        clearTimeout(timer);
        if (code === 0) resolve(stdout);
        else reject(new Error(`pokox_e2e_probe exited ${code}: ${stderr}`));
      });
    });
    assert.match(probeOut, /E2E_OK/);

    const clientOut = await new Promise<string>((resolve, reject) => {
      const p = spawn(
        clientExe,
        ['--control-port', String(ctrlPort), '--handle', 'Mysti', '--ticks', '3', '--fb-token', fbToken],
        { stdio: ['ignore', 'pipe', 'pipe'] },
      );
      let stdout = '';
      let stderr = '';
      const timer = setTimeout(() => {
        p.kill();
        reject(new Error(`pokox_client timeout: ${stderr}`));
      }, 8000);
      p.stdout!.on('data', (d) => { stdout += d.toString('utf8'); });
      p.stderr!.on('data', (d) => { stderr += d.toString('utf8'); });
      p.on('exit', (code) => {
        clearTimeout(timer);
        if (code === 0) resolve(stdout);
        else reject(new Error(`pokox_client exited ${code}: ${stderr}`));
      });
    });
    assert.match(clientOut, /POKOX_CLIENT_OK mode=online/);
  } finally {
    hostProc?.kill();
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  }
});
