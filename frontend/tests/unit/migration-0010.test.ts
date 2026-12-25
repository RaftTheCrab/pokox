import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0010';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0010_portal_bff_persistence.sql');

describe('migration 0010 (portal BFF persistence)', () => {
  it('file on disk matches the embedded canonical SQL', () => {
    const fromDisk = readFileSync(FILE_PATH, 'utf8').replace(/\r\n/g, '\n');
    expect(fromDisk).toBe(K_PORTAL_MIGRATION_SQL);
  });

  it('wraps the migration in a transaction', () => {
    expect(K_PORTAL_MIGRATION_SQL).toMatch(/^\s*--/m);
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

  it('creates additive tables in the portal schema with no destructive statements', () => {
    for (const table of [
      'portal.direct_messages',
      'portal.communities',
      'portal.community_members',
      'portal.support_tickets',
      'portal.player_favorites',
    ]) {
      expect(K_PORTAL_MIGRATION_SQL).toContain(`CREATE TABLE IF NOT EXISTS ${table}`);
    }
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
  });
});
