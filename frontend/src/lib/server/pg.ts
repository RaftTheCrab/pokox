// OD-6 D1 — Shared Postgres access for the portal's server-side stores.
//
// The DSN arrives as the POKOX_PG_URI Worker secret (Aiven, TLS-required) and
// must never be logged, echoed, or committed. On Cloudflare the connection goes
// through the Hyperdrive binding (pokox-pg): Workers cannot dial Aiven's
// non-standard port directly and workerd rejects Aiven's private Project CA, so
// Hyperdrive terminates origin TLS and pools upstream.
//
// IMPORTANT: the pool is per-request, not per-isolate. Hyperdrive closes idle
// client connections within tens of seconds, so a module-level pool reused
// across requests hands out dead sockets and queries hang forever (the runtime
// then kills the request as hung). The pool is attached to the Cloudflare
// request context: fresh for each request, shared by every store call inside
// that request. When the request ends, workerd invalidates open sockets; the
// pool's error handler swallows the resulting teardown noise. Outside a
// Cloudflare request (local dev, scripts, unit tests) a plain long-lived Node
// pool is safe and is used instead.
// All statements across the store layer are parameterized — values are never
// concatenated into SQL strings.
import { Pool } from 'pg';
import { getCloudflareContext } from '@opennextjs/cloudflare';
import { K_PORTAL_MIGRATION_SQL } from './migration-0003';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0004_SQL } from './migration-0004';

type CfContext = {
  env?: { HYPERDRIVE?: { connectionString?: string } };
  __pokoxPgPool?: Pool;
};

let nodePool: Pool | null = null;

/**
 * Resolves the origin connection string: the Hyperdrive binding when running
 * inside a Cloudflare request (TLS and pooling are Hyperdrive's job there),
 * otherwise the POKOX_PG_URI secret (local dev, scripts, unit tests).
 */
function resolveConnectionString(): { uri: string; viaHyperdrive: boolean; cfCtx?: CfContext } {
  try {
    const cfCtx = getCloudflareContext() as unknown as CfContext;
    const hd = cfCtx?.env?.HYPERDRIVE;
    if (hd && typeof hd.connectionString === 'string' && hd.connectionString.length > 0) {
      return { uri: hd.connectionString, viaHyperdrive: true, cfCtx };
    }
  } catch {
    // No Cloudflare request context here (unit tests, plain Node) — fall through.
  }
  const uri = process.env.POKOX_PG_URI;
  if (!uri || uri.length === 0) {
    throw new Error('POKOX_PG_URI is not set (server persistence unavailable)');
  }
  return { uri, viaHyperdrive: false };
}

export function getPool(): Pool {
  const { uri, viaHyperdrive, cfCtx } = resolveConnectionString();
  if (viaHyperdrive && cfCtx) {
    // Per-request pool (see file header): never reused across requests.
    if (!cfCtx.__pokoxPgPool) {
      const p = new Pool({
        connectionString: uri,
        max: 2,
        connectionTimeoutMillis: 10_000,
      });
      // Swallow teardown errors when the request ends and sockets die.
      p.on('error', () => {});
      cfCtx.__pokoxPgPool = p;
    }
    return cfCtx.__pokoxPgPool;
  }
  if (!nodePool) {
    nodePool = new Pool({
      connectionString: uri,
      max: 2,
      // Direct connections (local dev) must speak TLS to Aiven.
      ssl: { rejectUnauthorized: false },
      connectionTimeoutMillis: 10_000,
    });
    nodePool.on('error', () => {});
  }
  return nodePool;
}

let schemaReady: Promise<void> | null = null;

/**
 * Applies migration 0003 once per isolate, idempotently. Safe to race with the
 * host's migration runner: every statement is IF NOT EXISTS / guarded. Every
 * caller awaits the same in-flight application; a failed application resets
 * the promise so the next caller retries.
 */
export async function ensureSchema(): Promise<void> {
  if (schemaReady === null) {
    const applied = getPool()
      .query(K_PORTAL_MIGRATION_SQL)
      .then(() => getPool().query(K_PORTAL_MIGRATION_0004_SQL))
      .then(() => undefined);
    schemaReady = applied;
    // Reset on failure so the next caller retries (floating handled rejection).
    applied.catch(() => {
      schemaReady = null;
    });
  }
  await schemaReady;
}

/** Test hook: forget the cached pool and schema promise. */
export function resetPoolForTests(): void {
  nodePool = null;
  schemaReady = null;
}
