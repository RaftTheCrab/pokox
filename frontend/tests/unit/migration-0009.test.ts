// OD-1 D3 — Migration 0009 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored from 0006), every
// statement must be idempotent so the portal and the host's migration runner
// can race, and the table must carry the spec shape (account_id, type,
// payload jsonb, read_at) without touching host-owned tables.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0009';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0009_portal_notifications.sql');

describe('migration 0009 (portal notifications)', () => {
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

  it('creates the notifications table in the portal schema with the spec D3 shape', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE TABLE IF NOT EXISTS portal.notifications');
    for (const column of ['account_id', 'type', 'payload', 'read_at', 'created_at']) {
      expect(K_PORTAL_MIGRATION_SQL).toContain(column);
    }
    expect(K_PORTAL_MIGRATION_SQL).toContain('jsonb');
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE SCHEMA IF NOT EXISTS portal;');
    // Additive only — nothing host-owned touched. Statement body only; the
    // header comment names the account_id-by-value rule itself.
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/REFERENCES/i);
  });
});
