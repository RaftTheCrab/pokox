import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  createPlayerSourceFromPool,
  threadKeyFor,
  type MinimalPgPool,
} from '../src/player-source.ts';

function fakePool() {
  const favorites = new Map<string, Set<string>>();
  const messages: Array<{ id: string; thread_key: string; from_username: string; to_username: string; body: string; read: boolean; created_at: Date }> = [
    {
      id: 'dm_1',
      thread_key: threadKeyFor('amy', 'bob'),
      from_username: 'bob',
      to_username: 'amy',
      body: 'hey amy',
      read: false,
      created_at: new Date('2026-12-24T00:00:00Z'),
    },
  ];

  const communities: Array<{ id: string; name: string; description: string; creator_username: string; created_at: Date }> = [];
  const members = new Map<string, Set<string>>();
  const tickets: Array<{ id: string; username: string; subject: string; category: string; message: string; status: string; created_at: Date }> = [];

  const pool: MinimalPgPool = {
    async query(sql: string, values: unknown[] = []) {
      if (sql.includes('DELETE FROM portal.player_favorites')) {
        const user = String(values[0]);
        const word = String(values[1]);
        favorites.get(user)?.delete(word);
        return { rows: [], rowCount: 1 };
      }
      if (sql.includes('INSERT INTO portal.player_favorites')) {
        const user = String(values[0]);
        const word = String(values[1]);
        if (!favorites.has(user)) favorites.set(user, new Set());
        favorites.get(user)!.add(word);
        return { rows: [], rowCount: 1 };
      }
      if (sql.includes('SELECT game_word')) {
        const user = String(values[0]);
        return { rows: [...(favorites.get(user) ?? [])].map((game_word) => ({ game_word })) };
      }
      if (sql.includes('INSERT INTO portal.direct_messages')) {
        const row = {
          id: String(values[0]),
          thread_key: String(values[1]),
          from_username: String(values[2]),
          to_username: String(values[3]),
          body: String(values[4]),
          read: false,
          created_at: new Date('2026-12-24T00:01:00Z'),
        };
        messages.push(row);
        return { rows: [row], rowCount: 1 };
      }
      if (sql.includes('count(*)::text AS count')) {
        const me = String(values[0]);
        const count = messages.filter((m) => m.to_username.toLowerCase() === me && !m.read).length;
        return { rows: [{ count: String(count) }] };
      }
      if (sql.includes('UPDATE portal.direct_messages')) {
        const key = String(values[0]);
        const me = String(values[1]);
        let updated = 0;
        for (const m of messages) {
          if (m.thread_key === key && m.to_username.toLowerCase() === me && !m.read) {
            m.read = true;
            updated += 1;
          }
        }
        return { rows: [], rowCount: updated };
      }
      if (sql.includes('FROM portal.direct_messages')) {
        const me = String(values[0]);
        return {
          rows: messages.filter(
            (m) => m.from_username.toLowerCase() === me || m.to_username.toLowerCase() === me,
          ),
        };
      }
      if (sql.includes('INSERT INTO portal.communities')) {
        const row = {
          id: String(values[0]),
          name: String(values[1]),
          description: String(values[2]),
          creator_username: String(values[3]),
          created_at: new Date('2026-12-24T00:02:00Z'),
        };
        communities.push(row);
        members.set(row.id, new Set());
        return { rows: [], rowCount: 1 };
      }
      if (sql.includes('INSERT INTO portal.community_members')) {
        const id = String(values[0]);
        const user = String(values[1]).toLowerCase();
        if (!members.has(id)) members.set(id, new Set());
        members.get(id)!.add(user);
        return { rows: [], rowCount: 1 };
      }
      if (sql.includes('DELETE FROM portal.community_members')) {
        const id = String(values[0]);
        const user = String(values[1]).toLowerCase();
        members.get(id)?.delete(user);
        return { rows: [], rowCount: 1 };
      }
      if (sql.includes('FROM portal.communities c')) {
        const viewer = String(values[0]).toLowerCase();
        return {
          rows: communities.map((c) => ({
            ...c,
            members: members.get(c.id)?.size ?? 0,
            joined: members.get(c.id)?.has(viewer) ?? false,
          })),
        };
      }
      if (sql.includes('INSERT INTO portal.support_tickets')) {
        const row = {
          id: String(values[0]),
          username: String(values[1]),
          subject: String(values[2]),
          category: String(values[3]),
          message: String(values[4]),
          status: 'open',
          created_at: new Date('2026-12-24T00:03:00Z'),
        };
        tickets.push(row);
        return { rows: [row], rowCount: 1 };
      }
      if (sql.includes('COALESCE(SUM(delta), 0)::text AS balance')) {
        return { rows: [{ balance: '250' }] };
      }
      if (sql.includes('FROM ledger_entries')) {
        return {
          rows: [
            {
              id: 10,
              delta: 250,
              meta: { reason: 'starter_grant' },
              created_at: new Date('2026-12-24T00:00:00Z'),
            },
          ],
        };
      }
      if (sql.includes('FROM portal.support_tickets')) {
        const me = String(values[0]).toLowerCase();
        return { rows: tickets.filter((t) => t.username.toLowerCase() === me) };
      }
      return { rows: [] };
    },
  };

  return pool;
}

test('player-source favorites toggle cleanly', async () => {
  const pool = fakePool();
  const source = createPlayerSourceFromPool(async () => pool);

  const added = await source.setFavorite('Amy', 'Bakery', 'add');
  assert.equal(added.favorited, true);
  assert.deepEqual(added.favorites, ['bakery']);

  const removed = await source.setFavorite('amy', 'bakery', 'remove');
  assert.equal(removed.favorited, false);
  assert.deepEqual(removed.favorites, []);
});

test('player-source messages send, list, count unread, and mark thread read', async () => {
  const pool = fakePool();
  const source = createPlayerSourceFromPool(async () => pool);

  assert.equal(await source.countUnreadMessages('amy'), 1);
  const sent = await source.sendMessage('amy', 'bob', 'hello bob');
  assert.equal(sent.from, 'amy');
  assert.equal(sent.to, 'bob');
  assert.equal(sent.body, 'hello bob');
  assert.equal(await source.countUnreadMessages('bob'), 1);

  const list = await source.listMessages('amy');
  assert.equal(list.length, 2);

  const updated = await source.markThreadRead('amy', 'bob');
  assert.equal(updated, 1);
  assert.equal(await source.countUnreadMessages('amy'), 0);
});

test('player-source communities create, join, and leave cleanly', async () => {
  const pool = fakePool();
  const source = createPlayerSourceFromPool(async () => pool);

  const created = await source.createCommunity('amy', 'Builders', 'Poko Studio group');
  assert.equal(created.length, 1);
  assert.equal(created[0].joined, true);
  assert.equal(created[0].members, 1);

  const joined = await source.setCommunityMembership('bob', created[0].id, true);
  assert.equal(joined[0].members, 2);
  assert.equal(joined[0].joined, true);

  const left = await source.setCommunityMembership('bob', created[0].id, false);
  assert.equal(left[0].members, 1);
  assert.equal(left[0].joined, false);
});

test('player-source wallet reads balance and transactions from ledger_entries', async () => {
  const pool = fakePool();
  const source = createPlayerSourceFromPool(async () => pool);

  const wallet = await source.getWallet('u-123');
  assert.equal(wallet.balance, 250);
  assert.equal(wallet.transactions.length, 1);
  assert.equal(wallet.transactions[0].reason, 'starter_grant');
});

test('player-source support tickets create and list cleanly', async () => {
  const pool = fakePool();
  const source = createPlayerSourceFromPool(async () => pool);

  const res = await source.createTicket('amy', 'Launch issue', 'bug', 'Cannot launch demo world.');
  assert.equal(res.ticket.status, 'open');
  assert.equal(res.tickets.length, 1);
  assert.equal(res.tickets[0].subject, 'Launch issue');
});
