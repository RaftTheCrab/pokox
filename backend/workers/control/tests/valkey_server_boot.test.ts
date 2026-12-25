// OD-5 D4 (T-2) — server boot wiring for POKOX_VALKEY_URI.
//
// Two behaviors, probed on the real entrypoint (spawned as a child, since the
// wiring lives in the `isEntrypoint` branch):
//   1. unset → the in-memory store, unchanged behavior, no redis dependency.
//      This is criterion 4's proof at the boot level: the hermetic job sets
//      nothing and every other suite runs against this same code path.
//   2. set → decisions read and write the Valkey; the tier trips at the
//      policy limit, and a SECOND boot (the "restart") over the same Valkey
//      inherits the trip — row 11, closed at the server level.
//
// The probe route is GET /v1/catalog: the public default tier (limit 120) —
// the one tier an unauthenticated request actually gets rate-limited on
// (firebase/service tiers 401 before a hit is recorded).
import assert from 'node:assert/strict';
import net from 'node:net';
import { spawn, type ChildProcess } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import test from 'node:test';

const SERVER = resolve(import.meta.dirname, '../src/server.ts');
const D1_DIR = resolve(import.meta.dirname, '../../../storage/d1/schema');
const URI =
  process.env.POKOX_VALKEY_URI ||
  process.env.AIVEN_1_VALKEY_URI ||
  process.env.AIVEN_2_VALKEY_URI ||
  process.env.AIVEN_3_VALKEY_URI ||
  '';

/** A free loopback port (the entrypoint logs the port it was given). */
function freePort(): Promise<number> {
  return new Promise((resolvePort, rejectPort) => {
    const srv = net.createServer();
    srv.listen(0, '127.0.0.1', () => {
      const { port } = srv.address() as net.AddressInfo;
      srv.close(() => resolvePort(port));
    });
    srv.on('error', rejectPort);
  });
}

interface Boot {
  proc: ChildProcess;
  baseUrl: string;
  close: () => Promise<void>;
  stderr: string[];
}

async function bootServer(env: Record<string, string>): Promise<Boot> {
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-d4-boot-'));
  const stderr: string[] = [];
  const port = await freePort();
  const proc = spawn(process.execPath, [SERVER], {
    env: {
      ...process.env,
      ...env,
      POKO_DATA_DIR: tempRoot,
      POKO_D1_DIR: D1_DIR,
      POKOX_DEV_MODE: '1',
      PORT: String(port),
    },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  proc.stderr!.setEncoding('utf8');
  proc.stderr!.on('data', (chunk: string) => stderr.push(chunk));
  const baseUrl = await new Promise<string>((resolveBoot, rejectBoot) => {
    const timer = setTimeout(() => rejectBoot(new Error(`boot timeout: ${stderr.join('')}`)), 15_000);
    proc.stdout!.setEncoding('utf8');
    proc.stdout!.on('data', (chunk: string) => {
      if (/listening on /.test(chunk)) {
        clearTimeout(timer);
        resolveBoot(`http://127.0.0.1:${port}`);
      }
    });
    proc.on('exit', (code) => {
      clearTimeout(timer);
      rejectBoot(new Error(`server exited ${code}: ${stderr.join('')}`));
    });
  });
  return {
    proc,
    baseUrl,
    stderr,
    close: async () => {
      proc.kill('SIGKILL');
      await new Promise<void>((k) => proc.on('exit', () => k()));
      rmSync(tempRoot, { recursive: true, force: true });
    },
  };
}

async function catalog(baseUrl: string): Promise<Response> {
  return fetch(`${baseUrl}/v1/catalog`);
}

test('boot with POKOX_VALKEY_URI unset: the in-memory store, no redis dependency', async () => {
  const h = await bootServer({ POKOX_VALKEY_URI: '' });
  try {
    // Default tier, limit 120: 120 admitted (empty catalog 200s), #121 trips.
    let limited = 0;
    for (let i = 0; i < 121; ++i) {
      if ((await catalog(h.baseUrl)).status === 429) limited += 1;
    }
    assert.equal(limited, 1, 'the tier trips at the policy limit');
    // The server keeps running and nothing redis-shaped complained.
    assert.equal(h.proc.exitCode, null, 'the server keeps running');
    assert.ok(!/Valkey/.test(h.stderr.join('')), 'no Valkey warnings on an unset boot');
  } finally {
    await h.close();
  }
});

test('boot with POKOX_VALKEY_URI set: tier trips through Valkey and a second boot inherits the trip', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  // Both boots share a unique key prefix for this test run, so the second
  // boot's buckets ARE the first boot's without colliding with prior runs.
  const prefix = `test:boot:${Math.floor(Math.random() * 1e9)}:`;
  const h = await bootServer({ POKOX_VALKEY_URI: URI, POKOX_VALKEY_PREFIX: prefix });
  try {
    let limited = 0;
    for (let i = 0; i < 121; ++i) {
      if ((await catalog(h.baseUrl)).status === 429) limited += 1;
    }
    assert.equal(limited, 1, 'the tier trips at the policy limit through Valkey');

    // The "restart": a NEW server process over the same Valkey. The tier
    // STAYS tripped — quota does not reset with the process.
    const h2 = await bootServer({ POKOX_VALKEY_URI: URI, POKOX_VALKEY_PREFIX: prefix });
    try {
      const res = await catalog(h2.baseUrl);
      assert.equal(res.status, 429, 'the restarted server inherits the tripped tier');
      assert.ok(res.headers.get('retry-after'), '429 carries retry-after');
    } finally {
      await h2.close();
    }
  } finally {
    await h.close();
  }
});
