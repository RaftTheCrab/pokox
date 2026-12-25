// OD-8 D2 — Account-linkage unit tests: UID-first resolution, placeholder
// claim (state carry-over), adoption of mismatched-uid rows, fresh create,
// and idempotent re-linking. Same fake-pool mock pattern as store.test.ts.
import { beforeEach, describe, expect, it, vi } from 'vitest';

interface RecordedQuery {
  text: string;
  values: unknown[];
}

let queries: RecordedQuery[];
// Scripted answers: the Nth SELECT/UPDATE consumed in order.
let scripted: Array<{ rows: Record<string, unknown>[]; rowCount?: number }>;
let failOnPattern: { pattern: RegExp; error: Error } | null;

const fakeQuery = vi.fn(async (text: unknown, values?: unknown[]) => {
  const q = { text: String(text), values: values ?? [] };
  queries.push(q);
  if (failOnPattern && failOnPattern.pattern.test(q.text)) throw failOnPattern.error;
  if (scripted.length > 0) {
    const next = scripted.shift()!;
    return { rows: next.rows, rowCount: next.rowCount ?? next.rows.length };
  }
  return { rows: [], rowCount: 0 };
});

vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: { query: typeof fakeQuery }) => Promise<T>) => fn({ query: fakeQuery }),
}));

import { resolveVerifiedAccount } from '@/lib/server/account-link';

beforeEach(() => {
  queries = [];
  scripted = [];
  failOnPattern = null;
  fakeQuery.mockClear();
});

describe('resolveVerifiedAccount', () => {
  it('resolves a returning user by firebase_uid without any write', async () => {
    scripted = [{ rows: [{ user_id: 'u-abc', firebase_uid: 'fb-123', username: 'alice' }] }];
    const row = await resolveVerifiedAccount('fb-123', 'alice');
    expect(row.userId).toBe('u-abc');
    expect(queries).toHaveLength(1);
    expect(queries[0].text).toContain('WHERE firebase_uid = $1');
    expect(queries[0].values).toEqual(['fb-123']);
  });

  it('claims a placeholder row by username and upgrades firebase_uid (idempotent WHERE guard)', async () => {
    scripted = [
      { rows: [] }, // by-uid miss (first sign-in)
      { rows: [{ user_id: 'u-def', firebase_uid: 'fb-123', username: 'alice' }] }, // claim
    ];
    const row = await resolveVerifiedAccount('fb-123', 'alice');
    expect(row.userId).toBe('u-def');
    expect(queries[1].text).toContain('UPDATE pokox_accounts');
    expect(queries[1].values).toEqual(['fb-123', 'alice', 'portal:alice']);
    // A repeat sign-in hits step 1 instead — no second UPDATE ever targets
    // the row with a different uid.
  });

  it('claims case-insensitively against the stored username', async () => {
    scripted = [
      { rows: [] },
      { rows: [{ user_id: 'u-g', firebase_uid: 'fb-9', username: 'Alice' }] },
    ];
    const row = await resolveVerifiedAccount('fb-9', 'alice');
    expect(row.username).toBe('Alice');
    expect(queries[1].values).toEqual(['fb-9', 'alice', 'portal:alice']);
  });

  it('refuses to adopt an existing row whose uid differs (prevents handle takeover)', async () => {
    scripted = [
      { rows: [] }, // by-uid miss
      { rows: [] }, // claim misses (placeholder already replaced / different uid)
      { rows: [{ user_id: 'u-hij', firebase_uid: 'fb-victim', username: 'alice' }] },
    ];
    await expect(resolveVerifiedAccount('fb-new', 'alice')).rejects.toThrow(
      'Username is already linked to another account.',
    );
    expect(queries).toHaveLength(3);
    expect(queries[2].text).toContain('SELECT user_id, firebase_uid, username');
  });

  it('creates a fresh account linked to the firebase uid when nothing exists', async () => {
    scripted = [
      { rows: [] }, // by-uid miss
      { rows: [] }, // claim miss
      { rows: [] }, // adopt miss
      { rows: [{ user_id: 'u-new', firebase_uid: 'fb-777', username: 'newplayer' }] },
    ];
    const row = await resolveVerifiedAccount('fb-777', 'newplayer');
    expect(row.userId).toBe('u-new');
    expect(row.firebaseUid).toBe('fb-777');
    expect(queries[3].text).toContain('INSERT INTO pokox_accounts');
    expect(queries[3].values[1]).toBe('fb-777');
    expect(queries[3].values[2]).toBe('newplayer');
  });

  it('throws after a lost create race with no recoverable row (route maps to 502)', async () => {
    scripted = [
      { rows: [] },
      { rows: [] },
      { rows: [] },
      { rows: [] }, // insert lost the race
      { rows: [] }, // race re-read also empty
    ];
    await expect(resolveVerifiedAccount('fb-000', 'ghost')).rejects.toThrow(
      'account resolution failed',
    );
  });

  it('parameterizes every statement (no value concatenation)', async () => {
    scripted = [{ rows: [{ user_id: 'u-x', firebase_uid: 'fb-x', username: "o'brien" }] }];
    await resolveVerifiedAccount('fb-x', "o'brien");
    for (const q of queries) {
      expect(q.text).not.toContain("o'brien");
      expect(q.text).not.toContain('fb-x');
    }
  });
});
