// OD-6 D1 — Migration 0003 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored), and every statement
// must be idempotent so the portal and the host's migration runner can race.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0003';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0003_portal_player_state.sql');

describe('migration 0003 (portal player state)', () => {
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
    // Strip comment lines BEFORE splitting on ';': the header comments
    // themselves contain semicolons and are not statements.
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

  it('never alters host-owned columns destructively', () => {
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE\s+pokox_accounts\s+ALTER/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE\s+pokox_friends\s+ALTER/i);
    expect(K_PORTAL_MIGRATION_SQL).toContain("DEFAULT 'host'");
  });
});
