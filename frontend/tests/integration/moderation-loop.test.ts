// OD-4 P5 D4 — DB-backed moderation-loop integration: a report files exactly
// one open case (backend `cases` table) citing its evidence pointer, the
// dedupe behavior holds on real Postgres, and the control plane's ops read
// source (the same module GET /v1/moderation/events|cases serve) surfaces
// the case and the PR #28 detector events newest-first. Self-skips without
// POKOX_PG_URI, so a bare `vitest run` stays hermetic; the CI job
// (.github/workflows/pr.yml, node-portal) provides the service DB and applies
// the backend migrations first.
import { readFileSync, readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { randomUUID } from 'node:crypto';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { Pool } from 'pg';

import { ensureSchema, resetPoolForTests } from '@/lib/server/pg';
import { recordModerationEvent } from '@/lib/server/moderation-store';
import { fileReport, ReportValidationError } from '@/lib/server/report-store';
// The control tree's ops read source — the exact module the
// GET /v1/moderation/* routes serve from. It is dependency-light (lazy pg),
// so it runs here where pg is installed. Extensionless per the frontend
// tree's bundler convention.
import { createPgModerationSource } from '../../../backend/workers/control/src/moderation-source';

const DB_URI = process.env.POKOX_PG_URI ?? '';

const pool = new Pool({
  connectionString: DB_URI || undefined,
  ssl: DB_URI && !/localhost|127\.0\.0\.1/.test(DB_URI) ? { rejectUnauthorized: false } : undefined,
  max: 2,
});

/** Mirrors backend/storage/postgres/migrate.sh bookkeeping (see economy-ledger.test.ts). */
async function applyBackendMigrations(): Promise<void> {
  await pool.query(
    `CREATE TABLE IF NOT EXISTS schema_migrations (
       name TEXT PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT now())`,
  );
  const dir = resolve(process.cwd(), '../backend/storage/postgres/migrations');
  for (const file of readdirSync(dir).filter((f) => f.endsWith('.sql')).sort()) {
    const applied = await pool.query('SELECT 1 FROM schema_migrations WHERE name = $1', [file]);
    if (applied.rows.length > 0) continue;
    await pool.query(readFileSync(resolve(dir, file), 'utf8'));
    await pool.query('INSERT INTO schema_migrations (name) VALUES ($1)', [file]);
  }
}

/** The host's identity tables (pokox_accounts/pokox_friends) — the portal's
 * migration 0003 alters them, so they must exist first (same harness as
 * economy-ledger.test.ts; the files are idempotent CREATE TABLE IF NOT EXISTS). */
async function applyHostIdentityMigrations(): Promise<void> {
  await pool.query(
    `CREATE TABLE IF NOT EXISTS pokox_schema_migrations (
       version int PRIMARY KEY, name text NOT NULL,
       applied_at timestamptz NOT NULL DEFAULT now())`,
  );
  const dir = resolve(process.cwd(), '../server/identity/migrations');
  for (const file of ['0001_accounts.sql', '0002_friends.sql']) {
    await pool.query(readFileSync(resolve(dir, file), 'utf8'));
  }
}

beforeAll(async () => {
  if (!DB_URI) return;
  await applyBackendMigrations();
  await applyHostIdentityMigrations();
  await ensureSchema();
});

afterAll(async () => {
  await pool.end();
  resetPoolForTests();
});

describe.skipIf(!DB_URI)('moderation loop (report → case → ops read)', () => {
  const word = `report-${randomUUID().slice(0, 8)}`.toLowerCase().replace(/[^a-z0-9-]/g, '');

  it('a chat report files exactly one open case citing the chat row as evidence', async () => {
    // One real chat row to cite (the row GET /chat served the reporter).
    const chat = await pool.query(
      `INSERT INTO portal.pokox_chat_messages (game_word, author_uid, author_username, body)
       VALUES ($1, 'fb-reporter', 'reporter', 'say the words') RETURNING id`,
      [word],
    );
    const chatRowId = String(chat.rows[0].id);

    const result = await fileReport({
      gameWord: word,
      reportedBy: 'reporter',
      evidence: { kind: 'chat', evidenceRowId: chatRowId },
      note: 'lobby spam',
    });
    expect(result.deduped).toBe(false);

    const rows = await pool.query(
      `SELECT id, subject, signal, detail, state FROM cases WHERE id = $1`,
      [Number(result.caseId)],
    );
    expect(rows.rows).toHaveLength(1);
    const row = rows.rows[0] as { subject: string; signal: string; detail: Record<string, string>; state: string };
    expect(row.subject).toBe(`game:${word}`);
    expect(row.signal).toBe('player_report');
    expect(row.state).toBe('open');
    expect(row.detail).toEqual({
      evidence_type: 'chat_row',
      evidence: chatRowId,
      game_word: word,
      reported_by: 'reporter',
      note: 'lobby spam',
    });
  });

  it('the same reporter reporting the same evidence twice files ONE case; a second reporter files their own', async () => {
    const chat = await pool.query(
      `INSERT INTO portal.pokox_chat_messages (game_word, author_uid, author_username, body)
       VALUES ($1, 'fb-dup', 'dupster', 'flood flood flood') RETURNING id`,
      [word],
    );
    const chatRowId = String(chat.rows[0].id);
    const first = await fileReport({
      gameWord: word,
      reportedBy: 'dupster',
      evidence: { kind: 'chat', evidenceRowId: chatRowId },
    });
    const retry = await fileReport({
      gameWord: word,
      reportedBy: 'dupster',
      evidence: { kind: 'chat', evidenceRowId: chatRowId },
    });
    expect(retry).toEqual({ caseId: first.caseId, deduped: true });

    const second = await fileReport({
      gameWord: word,
      reportedBy: 'witness',
      evidence: { kind: 'chat', evidenceRowId: chatRowId },
    });
    expect(second.deduped).toBe(false);
    expect(second.caseId).not.toBe(first.caseId);

    const count = await pool.query(
      `SELECT COUNT(*)::int AS n FROM cases
        WHERE subject = $1 AND signal = 'player_report' AND detail->>'evidence' = $2`,
      [`game:${word}`, chatRowId],
    );
    expect(count.rows[0]).toEqual({ n: 2 }); // one per reporter, never collapsed
  });

  it('a scene report cites the game\'s manifest CID; invented pointers are refused before any write', async () => {
    const cid = 'b'.repeat(64);
    const scene = await fileReport({
      gameWord: word,
      reportedBy: 'scene-watcher',
      evidence: { kind: 'scene', manifestCid: cid },
    });
    expect(scene.deduped).toBe(false);
    const row = await pool.query(`SELECT detail FROM cases WHERE id = $1`, [Number(scene.caseId)]);
    expect((row.rows[0] as { detail: Record<string, string> }).detail.evidence_type).toBe('manifest_cid');
    expect((row.rows[0] as { detail: Record<string, string> }).detail.evidence).toBe(cid);

    await expect(
      fileReport({
        gameWord: word,
        reportedBy: 'inventor',
        evidence: { kind: 'chat', evidenceRowId: '999999999' },
      }),
    ).rejects.toBeInstanceOf(ReportValidationError);
    await expect(
      fileReport({
        gameWord: word,
        reportedBy: 'inventor',
        evidence: { kind: 'scene', manifestCid: 'not-a-cid' },
      }),
    ).rejects.toBeInstanceOf(ReportValidationError);
    const noRow = await pool.query(
      `SELECT COUNT(*)::int AS n FROM cases WHERE detail->>'reported_by' = 'inventor'`,
    );
    expect(noRow.rows[0]).toEqual({ n: 0 }); // refusals write nothing
  });

  it('the ops read source serves the report case and the detector events newest-first', async () => {
    // The PR #28 leg: a detector event lands in portal.moderation_events…
    await recordModerationEvent({
      source: 'portal_chat_flood',
      gameWord: word,
      suspectUids: [],
      suspectUsernames: ['dupster'],
      evidenceRowId: null,
      category: 'spam',
    });
    // …and one more report case, so ordering has something to compare.
    await fileReport({
      gameWord: word,
      reportedBy: 'latest-reporter',
      evidence: { kind: 'scene', manifestCid: 'c'.repeat(64) },
    });

    const source = createPgModerationSource(DB_URI);

    const cases = await source.listCases(50);
    expect(cases.length).toBeGreaterThanOrEqual(3);
    const mine = cases.filter((c) => c.subject === `game:${word}`);
    expect(mine.length).toBeGreaterThanOrEqual(3);
    // Newest-first: the latest report leads.
    expect(mine[0].detail.reported_by).toBe('latest-reporter');
    expect(mine[0].state).toBe('open');
    for (const c of mine) {
      expect(Object.keys(c).sort()).toEqual(['created_at', 'detail', 'id', 'signal', 'state', 'subject']);
      expect(JSON.stringify(c.detail)).not.toContain('moderator');
    }

    const events = await source.listEvents(50);
    expect(events.length).toBeGreaterThanOrEqual(1);
    const flood = events.find((e) => e.source === 'portal_chat_flood' && e.game_word === word);
    expect(flood).toBeDefined();
    expect(flood?.reason_code).toBe('MOD_SPAM');
    expect(flood?.evidence_row_id).toBeNull();
    // Newest-first ordering: each row's created_at is >= the next row's.
    for (let i = 0; i < events.length - 1; i++) {
      expect(events[i].created_at >= events[i + 1].created_at).toBe(true);
    }
  });
});
