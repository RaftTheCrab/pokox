import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';

test('Live E2E: Control Plane + pokox_host + pokox_e2e_probe + pokox_client', async () => {
  const hostExe = join(process.cwd(), 'build-msvc', 'pokox_host.exe');
  const probeExe = join(process.cwd(), 'build-msvc', 'pokox_e2e_probe.exe');
  const clientExe = join(process.cwd(), 'build-msvc', 'pokox_client.exe');
  assert.ok(existsSync(hostExe), `missing ${hostExe}`);
  assert.ok(existsSync(probeExe), `missing ${probeExe}`);
  assert.ok(existsSync(clientExe), `missing ${clientExe}`);

  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-e2e-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret: 'e2e_secret',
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
      headers: { 'content-type': 'application/json' },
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
      const p = spawn(probeExe, ['--control-port', String(ctrlPort)], {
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
        ['--control-port', String(ctrlPort), '--handle', 'Mysti', '--ticks', '3'],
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
  }
});
