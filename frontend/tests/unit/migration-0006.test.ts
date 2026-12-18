// OD-1 D2 — Migration 0006 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored from 0004), every
// statement must be idempotent so the portal and the host's migration runner
// can race, and the table must be append-only by construction.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0006';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0006_portal_moderation_events.sql');

describe('migration 0006 (portal moderation events)', () => {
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

  it('creates the append-only event table in the portal schema with the spec D3 shape', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE TABLE IF NOT EXISTS portal.moderation_events');
    for (const column of [
      'source',
      'game_word',
      'suspect_uids',
      'suspect_usernames',
      'evidence_row_id',
      'category',
      'reason_code',
      'created_at',
    ]) {
      expect(K_PORTAL_MIGRATION_SQL).toContain(column);
    }
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE SCHEMA IF NOT EXISTS portal;');
    // Append-only, never destructive, nothing host-owned touched. Statement
    // body only — the header comment names the UPDATE/DELETE rule itself.
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
    const withoutComments = K_PORTAL_MIGRATION_SQL.replace(/^--[^\n]*$/gm, '');
    expect(withoutComments).not.toMatch(/\b(UPDATE|DELETE)\b/i);
    // Moderation events never carry moderator identity (CoC §2/§4) — checked
    // on the statement body, since comments may name the rule itself.
    expect(withoutComments.toLowerCase()).not.toContain('moderator');
  });
});
