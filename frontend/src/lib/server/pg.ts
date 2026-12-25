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
import { Pool, type PoolClient } from 'pg';
import { getCloudflareContext } from '@opennextjs/cloudflare';
import { K_PORTAL_MIGRATION_SQL } from './migration-0003';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0004_SQL } from './migration-0004';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0005_SQL } from './migration-0005';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0006_SQL } from './migration-0006';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0007_SQL } from './migration-0007';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0008_SQL } from './migration-0008';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0009_SQL } from './migration-0009';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0010_SQL } from './migration-0010';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0011_SQL } from './migration-0011';
import { K_PORTAL_MIGRATION_SQL as K_PORTAL_MIGRATION_0012_SQL } from './migration-0012';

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
    const disableSsl = /sslmode=disable/.test(uri);
    let connStr = uri;
    if (!disableSsl) {
      // pg-connection-string treats sslmode=require as verify-full and overrides
      // the explicit `ssl` option below, breaking Aiven's private CA in local dev.
      try {
        const parsed = new URL(uri);
        parsed.searchParams.delete('sslmode');
        connStr = parsed.toString();
      } catch {
        // leave connStr as-is if URL parsing fails
      }
    }
    nodePool = new Pool({
      connectionString: connStr,
      max: 2,
      ssl: disableSsl ? undefined : { rejectUnauthorized: false },
      connectionTimeoutMillis: 10_000,
    });
    nodePool.on('error', () => {});
  }
  return nodePool;
}

let schemaReady: Promise<void> | null = null;

/** Portal migrations in application order, each guarded by its ledger row. */
const PORTAL_MIGRATIONS: ReadonlyArray<{ version: number; sql: string }> = [
  { version: 3, sql: K_PORTAL_MIGRATION_SQL },
  { version: 4, sql: K_PORTAL_MIGRATION_0004_SQL },
  { version: 5, sql: K_PORTAL_MIGRATION_0005_SQL },
  { version: 6, sql: K_PORTAL_MIGRATION_0006_SQL },
  { version: 7, sql: K_PORTAL_MIGRATION_0007_SQL },
  { version: 8, sql: K_PORTAL_MIGRATION_0008_SQL },
  { version: 9, sql: K_PORTAL_MIGRATION_0009_SQL },
  { version: 10, sql: K_PORTAL_MIGRATION_0010_SQL },
  { version: 11, sql: K_PORTAL_MIGRATION_0011_SQL },
  { version: 12, sql: K_PORTAL_MIGRATION_0012_SQL },
];

/**
 * Versions already recorded in the migration ledger. A missing ledger table
 * (fresh database where the portal connects before the host) means nothing
 * has been applied yet; any other failure surfaces to the caller.
 */
async function appliedMigrationVersions(): Promise<Set<number>> {
  try {
    const res = await getPool().query<{ version: number }>(
      'SELECT version FROM pokox_schema_migrations WHERE version >= 3 AND version <= 12',
    );
    return new Set(res.rows.map((row) => Number(row.version)));
  } catch (err) {
    if ((err as { code?: string }).code === '42P01') return new Set();
    throw err;
  }
}

/**
 * Runs `fn` inside an explicit transaction. Hyperdrive's managed query cache
 * (on by default; not disableable with the current API-token permissions)
 * serves pooled statements from a snapshot keyed on query text — repeated
 * identical SELECTs returned results that predated rows created seconds
 * earlier (OD-8: "account resolution failed" on every authenticated GET after
 * a successful sign-in POST; the fresh INSERT's row was invisible to the
 * same-text SELECT). workerd statements inside an explicit transaction always
 * hit the origin — diagnostic-confirmed 2026-12-18 (plain SELECT and a
 * comment-busting variant both served stale results; the transaction-wrapped
 * read saw the fresh row). All freshness-critical reads — anything that must
 * observe rows written moments earlier, or whose staleness corrupts an
 * adopt-or-create flow — go through this helper.
 */
export async function withFreshRead<T>(fn: (client: PoolClient) => Promise<T>): Promise<T> {
  const client = await getPool().connect();
  try {
    await client.query('BEGIN');
    const result = await fn(client);
    await client.query('COMMIT');
    return result;
  } catch (err) {
    try {
      await client.query('ROLLBACK');
    } catch {
      // connection already gone; nothing to roll back
    }
    throw err;
  } finally {
    client.release();
  }
}

/**
 * Ledger writes (OD-4 P5 D1): same shape as withFreshRead but at
 * SERIALIZABLE isolation — plan-21 requires it for the economy's
 * whole-transaction posts, where a balance read and its debit must not
 * interleave with a concurrent purchase. Serialization failures (40001)
 * surface to the caller: nothing partial is ever written.
 */
export async function withSerializableWrite<T>(fn: (client: PoolClient) => Promise<T>): Promise<T> {
  const client = await getPool().connect();
  try {
    await client.query('BEGIN ISOLATION LEVEL SERIALIZABLE');
    const result = await fn(client);
    await client.query('COMMIT');
    return result;
  } catch (err) {
    try {
      await client.query('ROLLBACK');
    } catch {
      // connection already gone; nothing to roll back
    }
    throw err;
  } finally {
    client.release();
  }
}

/**
 * Applies the portal migrations once per isolate, idempotently. Safe to race
 * with the host's migration runner: every statement is guarded, and a
 * migration whose ledger row already exists is skipped entirely.
 *
 * The ledger gate matters for 0005 specifically: migrations 0003/0004 create
 * their tables unqualified, so re-running them after 0005 moved those tables
 * into the portal schema would resurrect empty phantom tables in public, and
 * 0005's guarded move would then collide ('relation already exists in schema
 * portal') on every subsequent isolate. Every caller awaits the same
 * in-flight application; a failed application resets the promise so the next
 * caller retries.
 */
export async function ensureSchema(): Promise<void> {
  if (schemaReady === null) {
    const applied = appliedMigrationVersions().then((done) => {
      let chain: Promise<unknown> = Promise.resolve();
      for (const migration of PORTAL_MIGRATIONS) {
        if (done.has(migration.version)) continue;
        chain = chain.then(() => getPool().query(migration.sql));
      }
      return chain.then(() => undefined);
    });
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
