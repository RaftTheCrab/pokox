// OD-1 D1 — Feedback store unit tests. The pg module is mocked wholesale
// (vi.mock('@/lib/server/pg')), mirroring chat-store.test.ts: a scripted fake
// pool records every statement so the tests prove parameterized statements
// only, the flip-on-double-vote rule (same value toggles OFF, opposite value
// flips, first vote inserts), and the honest like-% aggregate math.
import { beforeEach, describe, expect, it, vi } from 'vitest';

// -- Fake pg plumbing (mirrors chat-store.test.ts) ---------------------------

interface RecordedQuery {
  text: string;
  values: unknown[];
}

let queries: RecordedQuery[];
let existingRow: { value: number } | null;
let aggRow: { likes: number; total: number };
let failNextQuery: Error | null;

const fakeQuery = vi.fn(async (text: unknown, values?: unknown[]) => {
  const q = { text: String(text), values: values ?? [] };
  queries.push(q);
  if (failNextQuery) {
    const error = failNextQuery;
    failNextQuery = null;
    throw error;
  }
  if (/SELECT value FROM portal\.game_feedback/.test(q.text)) {
    return { rows: existingRow ? [existingRow] : [], rowCount: existingRow ? 1 : 0 };
  }
  if (/INSERT INTO portal\.game_feedback/.test(q.text)) {
    return { rows: [], rowCount: 1 };
  }
  if (/UPDATE portal\.game_feedback/.test(q.text)) {
    return { rows: [], rowCount: 1 };
  }
  if (/DELETE FROM portal\.game_feedback/.test(q.text)) {
    return { rows: [], rowCount: 1 };
  }
  if (/COUNT\(\*\) FILTER/.test(q.text)) {
    return { rows: [aggRow], rowCount: 1 };
  }
  return { rows: [], rowCount: 0 };
});

vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: { query: typeof fakeQuery }) => Promise<T>) =>
    fn({ query: fakeQuery }),
}));

import {
  computeLikePct,
  readLikePcts,
  setGameFeedback,
} from '@/lib/server/feedback-store';

beforeEach(() => {
  queries = [];
  existingRow = null;
  aggRow = { likes: 0, total: 0 };
  failNextQuery = null;
  fakeQuery.mockClear();
});

describe('computeLikePct (aggregate math)', () => {
  it('0 votes: null — an absent badge, never a fabricated 0%', () => {
    expect(computeLikePct(0, 0)).toBeNull();
  });

  it('1 vote: all-like reads 100, all-dislike reads 0', () => {
    expect(computeLikePct(1, 0)).toBe(100);
    expect(computeLikePct(0, 1)).toBe(0);
  });

  it('2 votes: 50% split', () => {
    expect(computeLikePct(1, 1)).toBe(50);
  });

  it('3 votes: rounds to the nearest whole percent', () => {
    expect(computeLikePct(2, 1)).toBe(67); // 66.67 → 67
    expect(computeLikePct(1, 2)).toBe(33); // 33.33 → 33
  });
});

describe('setGameFeedback', () => {
  it('first vote inserts a like and reports the honest aggregate', async () => {
    existingRow = null;
    aggRow = { likes: 1, total: 1 };
    const state = await setGameFeedback('bakery', 'u-1', 1);
    expect(state).toEqual({ voted: 1, likePct: 100 });
    expect(queries[0].text).toContain('SELECT value FROM portal.game_feedback');
    expect(queries[1].text).toContain('INSERT INTO portal.game_feedback');
    expect(queries[1].values).toEqual(['bakery', 'u-1', 1]);
  });

  it('double-vote (same value) toggles the vote off, never errors', async () => {
    existingRow = { value: 1 };
    aggRow = { likes: 2, total: 3 }; // this rater's like was just removed
    const state = await setGameFeedback('bakery', 'u-1', 1);
    expect(state).toEqual({ voted: null, likePct: 67 });
    expect(queries[1].text).toContain('DELETE FROM portal.game_feedback');
    expect(queries[1].values).toEqual(['bakery', 'u-1']);
  });

  it('voting the opposite value flips the stored row', async () => {
    existingRow = { value: 1 };
    aggRow = { likes: 0, total: 2 };
    const state = await setGameFeedback('bakery', 'u-1', -1);
    expect(state).toEqual({ voted: -1, likePct: 0 });
    expect(queries[1].text).toContain('UPDATE portal.game_feedback');
    expect(queries[1].values).toEqual(['bakery', 'u-1', -1]);
  });

  it('every statement is parameterized — values never concatenated', async () => {
    existingRow = { value: -1 };
    aggRow = { likes: 0, total: 1 };
    await setGameFeedback('playground', 'u-with-quotes', -1);
    for (const q of queries) {
      expect(q.text).not.toContain('playground');
      expect(q.text).not.toContain('u-with-quotes');
    }
  });
});

describe('readLikePcts (catalog overlay read)', () => {
  it('maps each listed game: pct when votes exist, null when not', async () => {
    aggRow = { likes: 0, total: 0 }; // unused here; the fake returns real rows below
    fakeQuery.mockImplementation(async (text: unknown, values?: unknown[]) => {
      const q = { text: String(text), values: values ?? [] };
      queries.push(q);
      if (/GROUP BY game_id/.test(q.text)) {
        return {
          rows: [
            { game_id: 'bakery', likes: 7, total: 8 },
            { game_id: 'playground', likes: 0, total: 3 },
          ],
          rowCount: 2,
        };
      }
      return { rows: [], rowCount: 0 };
    });
    const pcts = await readLikePcts(['bakery', 'playground', 'unvoted']);
    expect(pcts.get('bakery')).toBe(88); // 7/8 = 87.5 → 88
    expect(pcts.get('playground')).toBe(0);
    expect(pcts.get('unvoted')).toBeNull();
    // node-postgres sends the whole array as ONE bind parameter for ANY($1).
    expect(queries[0].values).toEqual([['bakery', 'playground', 'unvoted']]);
  });

  it('empty game list skips the database entirely', async () => {
    const pcts = await readLikePcts([]);
    expect(pcts.size).toBe(0);
    expect(queries).toHaveLength(0);
  });
});
