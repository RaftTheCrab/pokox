// OD-8 D1 — Chat-history store unit tests. The pg module is mocked wholesale
// (vi.mock('@/lib/server/pg')), mirroring store.test.ts: a scripted fake pool
// records every statement so the tests prove parameterized statements only,
// the 256-char cap enforced in the store, game-word validation, and the
// newest-last mapping of history rows.
import { beforeEach, describe, expect, it, vi } from 'vitest';

// -- Fake pg plumbing (mirrors store.test.ts) --------------------------------

interface RecordedQuery {
  text: string;
  values: unknown[];
}

let queries: RecordedQuery[];
let historyRows: Array<{
  id: string | number;
  author_uid: string;
  author_username: string | null;
  body: string;
  created_at: Date | string;
}>;
let failNextQuery: Error | null;

const fakeQuery = vi.fn(async (text: unknown, values?: unknown[]) => {
  const q = { text: String(text), values: values ?? [] };
  queries.push(q);
  if (failNextQuery) {
    const error = failNextQuery;
    failNextQuery = null;
    throw error;
  }
  if (/INSERT INTO portal\.pokox_chat_messages/.test(q.text)) {
    return { rows: [], rowCount: 1 };
  }
  if (/FROM portal\.pokox_chat_messages/.test(q.text)) {
    return { rows: historyRows, rowCount: historyRows.length };
  }
  return { rows: [], rowCount: 0 };
});

vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: { query: typeof fakeQuery }) => Promise<T>) => fn({ query: fakeQuery }),
}));

import {
  CHAT_HISTORY_LIMIT,
  CHAT_MESSAGE_CAP,
  ChatMessageValidationError,
  readChatHistory,
  writeChatMessage,
} from '@/lib/server/chat-store';

beforeEach(() => {
  queries = [];
  historyRows = [];
  failNextQuery = null;
  fakeQuery.mockClear();
});

describe('writeChatMessage', () => {
  it('persists a message with a parameterized INSERT and the session username', async () => {
    await writeChatMessage('bakery', 'u-000000000001', 'alice', '  hello world  ');
    expect(queries).toHaveLength(1);
    expect(queries[0].values).toEqual(['bakery', 'u-000000000001', 'alice', 'hello world']);
    expect(queries[0].text).toContain('INSERT INTO portal.pokox_chat_messages');
    expect(queries[0].text).not.toContain('hello world'); // parameterized, never concatenated
  });

  it('rejects an over-cap body without touching the database', async () => {
    await expect(
      writeChatMessage('bakery', 'u-000000000001', 'alice', 'x'.repeat(257)),
    ).rejects.toBeInstanceOf(ChatMessageValidationError);
    expect(queries).toHaveLength(0);
  });

  it('rejects an empty body and an empty uid without touching the database', async () => {
    await expect(
      writeChatMessage('bakery', 'u-000000000001', 'alice', '   '),
    ).rejects.toBeInstanceOf(ChatMessageValidationError);
    await expect(
      writeChatMessage('bakery', '   ', 'alice', 'hi'),
    ).rejects.toBeInstanceOf(ChatMessageValidationError);
    expect(queries).toHaveLength(0);
  });

  it('rejects a malformed game word without touching the database', async () => {
    await expect(
      writeChatMessage('../etc-passwd', 'u-000000000001', 'alice', 'hi'),
    ).rejects.toBeInstanceOf(ChatMessageValidationError);
    await expect(
      writeChatMessage('Bakery!', 'u-000000000001', 'alice', 'hi'),
    ).rejects.toBeInstanceOf(ChatMessageValidationError);
    expect(queries).toHaveLength(0);
  });

  it('accepts a body of exactly the cap', async () => {
    await expect(
      writeChatMessage('bakery', 'u-000000000001', 'alice', 'x'.repeat(CHAT_MESSAGE_CAP)),
    ).resolves.toBeUndefined();
    expect(queries).toHaveLength(1);
  });
});

describe('readChatHistory', () => {
  it('queries newest-first with a LIMIT and maps rows newest-last', async () => {
    historyRows = [
      { id: 2, author_uid: 'u-2', author_username: 'bob', body: 'second', created_at: new Date('2026-12-18T10:01:00Z') },
      { id: 1, author_uid: 'u-1', author_username: null, body: 'first', created_at: '2026-12-18T10:00:00Z' },
    ];
    const rows = await readChatHistory('bakery');
    expect(queries[0].text).toContain('ORDER BY created_at DESC, id DESC');
    expect(queries[0].values).toEqual(['bakery', CHAT_HISTORY_LIMIT]);
    expect(rows.map((r) => r.body)).toEqual(['first', 'second']);
    expect(rows[0]).toMatchObject({
      id: '1',
      authorUid: 'u-1',
      authorUsername: null,
      body: 'first',
      createdAt: '2026-12-18T10:00:00.000Z',
    });
    expect(rows[1].createdAt).toBe('2026-12-18T10:01:00.000Z');
  });

  it('rejects a malformed game word without touching the database', async () => {
    await expect(readChatHistory('no spaces allowed')).rejects.toBeInstanceOf(
      ChatMessageValidationError,
    );
    expect(queries).toHaveLength(0);
  });

  it('surfaces database failures to the caller (mapped to 502 by the route)', async () => {
    failNextQuery = new Error('connection terminated');
    await expect(readChatHistory('bakery')).rejects.toThrow('connection terminated');
  });
});
