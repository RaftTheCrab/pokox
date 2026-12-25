// OD-1 D6 — Migration 0008 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored from 0007), every
// statement must be idempotent, and the migration must be purely additive —
// one recency index, no table or host-owned change.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0008';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0008_game_feedback_recency_idx.sql');

describe('migration 0008 (game_feedback recency index)', () => {
  it('file on disk matches the embedded canonical SQL', () => {
    const fromDisk = readFileSync(FILE_PATH, 'utf8').replace(/\r\n/g, '\n');
    expect(fromDisk).toBe(K_PORTAL_MIGRATION_SQL);
  });

  it('wraps the migration in a transaction', () => {
    expect(K_PORTAL_MIGRATION_SQL).toMatch(/^\s*--/m); // header comment present
    expect(K_PORTAL_MIGRATION_SQL).toContain('BEGIN;');
    expect(K_PORTAL_MIGRATION_SQL.trimEnd().endsWith('COMMIT;')).toBe(true);
  });

  it('every schema statement is idempotent or ledger-guarded', () => {
    const withoutComments = K_PORTAL_MIGRATION_SQL.replace(/^--[^\n]*$/gm, '');
    const statements = withoutComments
      .split(';')
      .map((s) => s.trim())
      .filter((s) => s.length > 0);
    expect(statements.length).toBeGreaterThan(0);
    for (const body of statements) {
      if (body.startsWith('BEGIN') || body.startsWith('COMMIT')) continue;
      const idempotent = /IF NOT EXISTS/.test(body) || /WHERE NOT EXISTS/.test(body);
      expect(idempotent, `statement not idempotent: ${body.slice(0, 80)}`).toBe(true);
    }
  });

  it('adds only the created_at index on game_feedback — nothing else touched', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE SCHEMA IF NOT EXISTS portal;');
    expect(K_PORTAL_MIGRATION_SQL).toContain(
      'CREATE INDEX IF NOT EXISTS game_feedback_created_at_idx\n  ON portal.game_feedback (created_at);',
    );
    // Additive only — no tables created or dropped, no host-owned changes.
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/CREATE\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+(TABLE|INDEX|COLUMN)/i);
    const withoutComments = K_PORTAL_MIGRATION_SQL.replace(/^--[^\n]*$/gm, '');
    expect(withoutComments).not.toMatch(/\b(UPDATE|DELETE)\b/i);
  });

  it('records ledger version 8', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain("SELECT 8, 'game_feedback_recency_idx'");
  });
});
