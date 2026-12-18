// OD-7 P1 — Migration 0005 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored from 0003/0004), and
// every statement must be idempotent so the portal and the host's migration
// runner can race.
//
// Test-pattern extension (OD-7 spec, documented here per the 0003/0004
// pattern): 0005's idempotence idiom is a to_regclass-guarded DO block.
// `ALTER TABLE ... SET SCHEMA` cannot carry IF NOT EXISTS, so each table move
// is wrapped in a DO $$ ... END $$ block guarded by
// `to_regclass('public.<table>') IS NOT NULL`. The per-statement rule below
// therefore admits, alongside IF NOT EXISTS / WHERE NOT EXISTS, the statements
// of such a guarded DO block, validated as a unit. Destructive bans stay as in
// 0004: no DROP TABLE, no DROP COLUMN.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0005';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0005_portal_schema.sql');

describe('migration 0005 (portal schema)', () => {
  it('file on disk matches the embedded canonical SQL', () => {
    const fromDisk = readFileSync(FILE_PATH, 'utf8').replace(/\r\n/g, '\n');
    expect(fromDisk).toBe(K_PORTAL_MIGRATION_SQL);
  });

  it('wraps the migration in a transaction', () => {
    expect(K_PORTAL_MIGRATION_SQL).toMatch(/^\s*--/m); // header comment present
    expect(K_PORTAL_MIGRATION_SQL).toContain('BEGIN;');
    expect(K_PORTAL_MIGRATION_SQL.trimEnd().endsWith('COMMIT;')).toBe(true);
  });

  it('every schema statement is idempotent, ledger-guarded, or to_regclass-guarded', () => {
    // Strip comment lines BEFORE splitting on ';': the header comments
    // themselves contain semicolons and are not statements.
    const withoutComments = K_PORTAL_MIGRATION_SQL.replace(/^--[^\n]*$/gm, '');
    // The DO block is the documented idempotence idiom for the un-guardable
    // SET SCHEMA moves; validate it as a unit, then exclude it from the
    // per-chunk scan below.
    const doBlock = withoutComments.match(/DO\s*\$\$[\s\S]*?END\s*\$\$;/);
    expect(doBlock, '0005 must carry a to_regclass-guarded DO block').not.toBeNull();
    const guarded = doBlock![0];
    expect(guarded).toContain("to_regclass('public.pokox_player_state')");
    expect(guarded).toContain("to_regclass('public.pokox_chat_messages')");
    expect((guarded.match(/ALTER\s+TABLE/gi) ?? []).length).toBe(2);
    // Remaining statements: BEGIN/COMMIT skipped, everything else must carry
    // an explicit idempotence or ledger guard.
    const remainder = withoutComments
      .replace(/^\s*BEGIN\s*;/, '')
      .replace(/DO\s*\$\$[\s\S]*?END\s*\$\$;/, '');
    const statements = remainder
      .split(';')
      .map((s) => s.trim())
      .filter((s) => s.length > 0);
    expect(statements.length).toBeGreaterThan(0);
    for (const body of statements) {
      if (body.startsWith('COMMIT')) continue;
      const idempotent = /IF NOT EXISTS/.test(body) || /WHERE NOT EXISTS/.test(body);
      expect(idempotent, `statement not idempotent: ${body.slice(0, 80)}`).toBe(true);
    }
  });

  it('moves exactly the two portal-exclusive tables and touches nothing host-owned', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE SCHEMA IF NOT EXISTS portal');
    expect(K_PORTAL_MIGRATION_SQL).toContain(
      'ALTER TABLE public.pokox_player_state SET SCHEMA portal',
    );
    expect(K_PORTAL_MIGRATION_SQL).toContain(
      'ALTER TABLE public.pokox_chat_messages SET SCHEMA portal',
    );
    expect(K_PORTAL_MIGRATION_SQL).toContain('INSERT INTO pokox_schema_migrations');
    expect(K_PORTAL_MIGRATION_SQL).toContain("SELECT 5, 'portal_schema'");
    // Host-owned tables are not named in any statement (comments aside).
    const withoutComments = K_PORTAL_MIGRATION_SQL.replace(/^--[^\n]*$/gm, '');
    expect(withoutComments).not.toContain('pokox_accounts');
    expect(withoutComments).not.toContain('pokox_friends');
    // No destructive statements, anywhere (comments included).
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
    // The manual rollback path is documented in the header comments.
    expect(K_PORTAL_MIGRATION_SQL).toMatch(/^--.*SET SCHEMA public;/m);
  });
});
