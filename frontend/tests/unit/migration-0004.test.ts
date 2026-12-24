// OD-8 D1 — Migration 0004 integrity: the SQL file on disk must match the
// embedded canonical string (host convention, mirrored from 0003), and every
// statement must be idempotent so the portal and the host's migration runner
// can race.
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';
import { K_PORTAL_MIGRATION_SQL } from '@/lib/server/migration-0004';

const FILE_PATH = resolve(process.cwd(), 'server/migrations/0004_portal_chat_history.sql');

describe('migration 0004 (portal chat history)', () => {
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

  it('creates the chat table with the declared shape and touches nothing host-owned', () => {
    expect(K_PORTAL_MIGRATION_SQL).toContain('CREATE TABLE IF NOT EXISTS pokox_chat_messages');
    for (const column of ['game_word', 'author_uid', 'author_username', 'body', 'created_at']) {
      expect(K_PORTAL_MIGRATION_SQL).toContain(column);
    }
    expect(K_PORTAL_MIGRATION_SQL).toContain('pokox_chat_messages_game_word_created_at_idx');
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+COLUMN/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/ALTER\s+TABLE/i);
    expect(K_PORTAL_MIGRATION_SQL).not.toMatch(/DROP\s+TABLE/i);
  });
});
