// OD-4 P5 D4 — the ops read source for the moderation loop.
//
// The moderation data a human reviews lives in two Postgres stores:
// `portal.moderation_events` (the PR #28 detector events — read through its
// existing `moderation_events_created_at_idx`) and the backend tree's `cases`
// table (migration 0003, where the portal's report endpoint files player
// reports). This module is the control plane's read-only view over both —
// newest-first, append-only, no UPDATE or DELETE anywhere.
//
// `pg` is loaded lazily so the control plane keeps its zero-dependency test
// posture: the module imports only pg *types* at load time, and the client is
// constructed only when a DSN is actually configured (the ops routes answer
// 503 fail-closed without one). The Postgres tables themselves come from
// their own migration trees — this module never creates or migrates anything
// (two-tree discipline).
export interface ModerationEventRow {
  id: number;
  source: string;
  game_word: string | null;
  suspect_uids: string[];
  suspect_usernames: string[];
  evidence_row_id: string | null;
  category: string;
  reason_code: string;
  created_at: string;
}

export interface ModerationCaseRow {
  id: number;
  subject: string;
  signal: string;
  detail: Record<string, unknown>;
  state: string;
  created_at: string;
}

export interface ModerationSource {
  listEvents(limit: number): Promise<ModerationEventRow[]>;
  listCases(limit: number): Promise<ModerationCaseRow[]>;
}

interface PgQueryResultRow {
  [column: string]: unknown;
}

interface MinimalPool {
  query(text: string, values?: unknown[]): Promise<{ rows: PgQueryResultRow[] }>;
}

function iso(value: unknown): string {
  return value instanceof Date ? value.toISOString() : String(value);
}

function stringArray(value: unknown): string[] {
  if (!Array.isArray(value)) return [];
  return value.filter((v): v is string => typeof v === 'string');
}

function detailObject(value: unknown): Record<string, unknown> {
  if (typeof value === 'string' && value.length > 0) {
    try {
      const parsed: unknown = JSON.parse(value);
      if (parsed && typeof parsed === 'object' && !Array.isArray(parsed)) {
        return parsed as Record<string, unknown>;
      }
    } catch {
      // Stored by the report endpoint as a JSONB object; a string here is
      // legacy shape — surfaced as an empty detail rather than a broken row.
    }
  }
  if (value && typeof value === 'object' && !Array.isArray(value)) {
    return value as Record<string, unknown>;
  }
  return {};
}

/**
 * A read-only ModerationSource over the shared Postgres instance. `uri` is
 * the POKOX_MODERATION_PG_URI (or POKOX_PG_URI) secret — never logged.
 */
export function createPgModerationSource(uri: string): ModerationSource {
  let poolPromise: Promise<MinimalPool> | null = null;

  const pool = (): Promise<MinimalPool> => {
    if (poolPromise === null) {
      poolPromise = (async () => {
        // Variable specifier, deliberate: `pg` is an optional dependency the
        // control plane loads only when a moderation DSN is configured. The
        // control tree installs no packages (type-stripped node --test), so
        // a literal specifier cannot resolve types from this tree — the
        // runtime import below resolves it where pg is actually installed.
        const pgSpecifier = 'pg';
        const { Pool } = await import(pgSpecifier);
        // ssl mirrors the portal's pool: local dev (sslmode=disable in the
        // DSN) speaks plain Postgres; a managed DSN requires TLS.
        return new Pool({
          connectionString: uri,
          max: 2,
          ssl: /sslmode=disable/.test(uri) ? undefined : { rejectUnauthorized: false },
        });
      })();
      // Reset on failure so the next request retries the connection.
      poolPromise.catch(() => {
        poolPromise = null;
      });
    }
    return poolPromise;
  };

  return {
    async listEvents(limit: number): Promise<ModerationEventRow[]> {
      const client = await pool();
      const res = await client.query(
        // Newest-first via the existing created_at index; id breaks ties.
        `SELECT id, source, game_word, suspect_uids, suspect_usernames, evidence_row_id, category, reason_code, created_at
           FROM portal.moderation_events
          ORDER BY created_at DESC, id DESC
          LIMIT $1`,
        [limit],
      );
      return res.rows.map((row) => ({
        id: Number(row.id),
        source: String(row.source),
        game_word: row.game_word === null || row.game_word === undefined ? null : String(row.game_word),
        suspect_uids: stringArray(row.suspect_uids),
        suspect_usernames: stringArray(row.suspect_usernames),
        evidence_row_id:
          row.evidence_row_id === null || row.evidence_row_id === undefined ? null : String(row.evidence_row_id),
        category: String(row.category),
        reason_code: String(row.reason_code),
        created_at: iso(row.created_at),
      }));
    },

    async listCases(limit: number): Promise<ModerationCaseRow[]> {
      const client = await pool();
      const res = await client.query(
        `SELECT id, subject, signal, detail, state, created_at
           FROM cases
          ORDER BY created_at DESC, id DESC
          LIMIT $1`,
        [limit],
      );
      return res.rows.map((row) => ({
        id: Number(row.id),
        subject: String(row.subject),
        signal: String(row.signal),
        detail: detailObject(row.detail),
        state: String(row.state),
        created_at: iso(row.created_at),
      }));
    },
  };
}
