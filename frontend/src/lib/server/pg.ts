// OD-6 D1 — Shared Postgres access for the portal's server-side stores.
//
// The DSN arrives as the POKOX_PG_URI Worker secret (Aiven, TLS-required) and
// must never be logged, echoed, or committed. On Cloudflare the connection goes
// through the Hyperdrive binding (pokox-pg): Workers cannot dial Aiven's
// non-standard port directly and workerd rejects Aiven's private Project CA, so
// Hyperdrive terminates origin TLS and pools. The pool is a lazy singleton per
// isolate: the first store call opens the connection, later calls reuse it.
// All statements across the store layer are parameterized — values are never
// concatenated into SQL strings.
import { Pool } from 'pg';
import { getCloudflareContext } from '@opennextjs/cloudflare';
import { K_PORTAL_MIGRATION_SQL } from './migration-0003';

let pool: Pool | null = null;

/**
 * Resolves the origin connection string: the Hyperdrive binding when running
 * inside a Cloudflare request (TLS and pooling are Hyperdrive's job there),
 * otherwise the POKOX_PG_URI secret (local dev, scripts, unit tests).
 */
function resolveConnectionString(): { uri: string; viaHyperdrive: boolean } {
  try {
    const ctx = getCloudflareContext() as unknown as {
      env?: { HYPERDRIVE?: { connectionString?: string } };
    };
    const hd = ctx.env?.HYPERDRIVE;
    if (hd && typeof hd.connectionString === 'string' && hd.connectionString.length > 0) {
      return { uri: hd.connectionString, viaHyperdrive: true };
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
  if (pool) return pool;
  const { uri, viaHyperdrive } = resolveConnectionString();
  pool = new Pool({
    connectionString: uri,
    max: 2,
    // Direct connections (local dev) must speak TLS to Aiven. Through
    // Hyperdrive the Worker-to-Hyperdrive hop is already secure and the origin
    // TLS handshake is Hyperdrive's responsibility, so no ssl option.
    ...(viaHyperdrive ? {} : { ssl: { rejectUnauthorized: false } }),
    connectionTimeoutMillis: 10_000,
  });
  // An idle-client network error must not crash the isolate.
  pool.on('error', () => {});
  return pool;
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
  pool = null;
  schemaReady = null;
}
