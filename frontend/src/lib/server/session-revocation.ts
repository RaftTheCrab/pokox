import { isPgConfigured } from '@/lib/server/bff-pg-store';
import { ensureSchema, getPool } from '@/lib/server/pg';

const MAX_MEMORY_REVOCATIONS = 25_000;
const memoryRevoked = new Map<string, number>(); // jti -> expiresAtMs

function pruneMemory(nowMs: number): void {
  for (const [jti, expMs] of memoryRevoked) {
    if (expMs <= nowMs) memoryRevoked.delete(jti);
  }
  while (memoryRevoked.size >= MAX_MEMORY_REVOCATIONS) {
    const oldest = memoryRevoked.keys().next().value;
    if (oldest === undefined) break;
    memoryRevoked.delete(oldest);
  }
}

/**
 * Records a revoked session token ID (jti) until its natural expiry so
 * logging out invalidates copied cookies server-side.
 */
export async function revokeSessionJti(jti: string, expSec: number): Promise<void> {
  if (!jti || !Number.isFinite(expSec)) return;
  const nowMs = Date.now();
  const expMs = Math.max(nowMs + 1000, expSec * 1000);
  if (memoryRevoked.size >= MAX_MEMORY_REVOCATIONS) pruneMemory(nowMs);
  memoryRevoked.set(jti, expMs);

  if (!isPgConfigured()) return;
  try {
    await ensureSchema();
    await getPool().query(
      `INSERT INTO portal.revoked_sessions (jti, expires_at)
       VALUES ($1, to_timestamp($2))
       ON CONFLICT (jti) DO NOTHING`,
      [jti, expSec],
    );
  } catch (err) {
    console.error('[session-revocation] failed to persist revocation:', err);
  }
}

/**
 * Returns true if the session jti has been revoked via logout.
 */
export async function isSessionJtiRevoked(jti: string | undefined): Promise<boolean> {
  if (!jti) return false;
  const nowMs = Date.now();
  const cachedExp = memoryRevoked.get(jti);
  if (cachedExp !== undefined) {
    if (cachedExp > nowMs) return true;
    memoryRevoked.delete(jti);
  }

  if (!isPgConfigured()) return false;
  try {
    await ensureSchema();
    const res = await getPool().query(
      `SELECT 1 FROM portal.revoked_sessions WHERE jti = $1 AND expires_at > now() LIMIT 1`,
      [jti],
    );
    return (res.rowCount ?? res.rows.length) > 0;
  } catch (err) {
    console.error('[session-revocation] revocation lookup failed:', err);
    return false;
  }
}

/** Test hook: clears the in-memory revocation cache. */
export function resetSessionRevocationsForTests(): void {
  memoryRevoked.clear();
}
