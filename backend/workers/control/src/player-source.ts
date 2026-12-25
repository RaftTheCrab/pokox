// Shared Postgres adapter for player-facing data consumed by Web, Client, and
// Studio (portal migration 0007 tables). Mirrors moderation-source.ts: lazy
// dynamic `pg` import so the control plane stays dependency-free for `node --test`.

import { createHash, randomBytes, randomUUID } from 'node:crypto';

export interface PlayerDirectMessage {
  id: string;
  from: string;
  to: string;
  body: string;
  read: boolean;
  at: string;
}

export interface PlayerCommunity {
  id: string;
  name: string;
  description: string;
  owner: string;
  members: number;
  joined: boolean;
  iconUrl?: string;
  isPrivate?: boolean;
  shout?: string;
  createdAt: string;
}

export interface PlayerTicket {
  id: string;
  subject: string;
  category: string;
  message: string;
  status: string;
  contactEmail?: string;
  priority?: string;
  platform?: string;
  referenceUrl?: string;
  screenshotDataUrl?: string;
  createdAt: string;
}

export interface CreatePlayerTicketInput {
  username: string;
  subject: string;
  category: string;
  message: string;
  contactEmail?: string;
  priority?: string;
  platform?: string;
  referenceUrl?: string;
  screenshotDataUrl?: string;
}

export interface PlayerStudioExperience {
  id: string;
  owner: string;
  name: string;
  genre: string;
  visibility: 'public' | 'private';
  description: string;
  visits: number;
  createdAt: string;
  updatedAt: string;
}

export interface PlayerStudioKeyMeta {
  id: string;
  owner: string;
  label: string;
  prefix: string;
  scopes: string[];
  createdAt: string;
}

export interface PlayerWalletTx {
  id: string;
  delta: number;
  reason: string;
  at: string;
}

export interface PlayerAvatarColors {
  head: string;
  torso: string;
  arms: string;
  legs: string;
}

export interface PlayerFriend {
  username: string;
  status: 'online' | 'playing' | 'offline';
  avatarColors: PlayerAvatarColors;
}

export interface PlayerFriendRequest {
  username: string;
  requestedAt: string;
  avatarColors: PlayerAvatarColors;
}

export type PlayerRelationship = 'self' | 'friends' | 'incoming' | 'outgoing' | 'none';

export interface PlayerSearchMatch {
  username: string;
  relationship: PlayerRelationship;
  avatarColors: PlayerAvatarColors;
}

export type AddFriendOutcome =
  | 'pending'
  | 'accepted'
  | 'exists'
  | 'self'
  | 'not_found'
  | 'limit';

export interface PlayerWallet {
  balance: number;
  transactions: PlayerWalletTx[];
}

export interface PlayerSource {
  getWallet(userId: string, limit?: number): Promise<PlayerWallet>;
  getFavorites(username: string): Promise<string[]>;
  setFavorite(username: string, word: string, action?: 'add' | 'remove'): Promise<{ favorited: boolean; favorites: string[] }>;
  listMessages(username: string, limit?: number): Promise<PlayerDirectMessage[]>;
  sendMessage(from: string, to: string, body: string): Promise<PlayerDirectMessage>;
  countUnreadMessages(username: string): Promise<number>;
  markThreadRead(reader: string, peer: string): Promise<number>;
  listCommunities(viewerUsername: string | null, limit?: number): Promise<PlayerCommunity[]>;
  createCommunity(owner: string, name: string, description: string, iconUrl?: string): Promise<PlayerCommunity[]>;
  setCommunityMembership(username: string, communityId: string, join: boolean): Promise<PlayerCommunity[]>;
  listTickets(username: string, limit?: number): Promise<PlayerTicket[]>;
  createTicket(
    input: CreatePlayerTicketInput,
  ): Promise<{ ticket: PlayerTicket; tickets: PlayerTicket[] }>;
  listStudioKeys(ownerUid: string): Promise<PlayerStudioKeyMeta[]>;
  createStudioKey(
    ownerUid: string,
    label: string,
    scopes: string[],
  ): Promise<{ key: PlayerStudioKeyMeta; plaintextSecret: string; keys: PlayerStudioKeyMeta[] }>;
  revokeStudioKey(ownerUid: string, id: string): Promise<PlayerStudioKeyMeta[]>;
  listFriends(username: string): Promise<PlayerFriend[]>;
  listFriendRequests(username: string): Promise<{
    incoming: PlayerFriendRequest[];
    outgoing: PlayerFriendRequest[];
  }>;
  addFriendRequest(username: string, target: string): Promise<AddFriendOutcome>;
  acceptFriendRequest(username: string, fromUsername: string): Promise<boolean>;
  declineFriendRequest(username: string, fromUsername: string): Promise<boolean>;
  cancelFriendRequest(username: string, toUsername: string): Promise<boolean>;
  removeFriend(username: string, target: string): Promise<boolean>;
  searchPlayers(viewerUsername: string, query: string): Promise<PlayerSearchMatch[]>;
  getPreferences(username: string): Promise<Record<string, unknown>>;
  setPreferences(username: string, patch: Record<string, unknown>): Promise<Record<string, unknown>>;
  listExperiences(username: string): Promise<PlayerStudioExperience[]>;
  createExperience(input: {
    owner: string;
    name: string;
    genre: string;
    visibility: 'public' | 'private';
    description: string;
  }): Promise<{ experience: PlayerStudioExperience; experiences: PlayerStudioExperience[] }>;
  setExperienceVisibility(
    owner: string,
    id: string,
    visibility: 'public' | 'private',
  ): Promise<PlayerStudioExperience[]>;
  deleteExperience(owner: string, id: string): Promise<PlayerStudioExperience[]>;
}

interface PgQueryResultRow {
  [column: string]: unknown;
}

export interface MinimalPgPool {
  query(text: string, values?: unknown[]): Promise<{ rows: PgQueryResultRow[]; rowCount?: number | null }>;
}

function iso(value: unknown): string {
  return value instanceof Date ? value.toISOString() : String(value);
}

const DEFAULT_AVATAR_COLORS: PlayerAvatarColors = {
  head: '#facc15',
  torso: '#2563eb',
  arms: '#facc15',
  legs: '#1f2937',
};

const HEX_COLOR = /^#[0-9a-f]{6}$/i;
const FRIEND_CAP = 50;

function sanitizeColors(raw: unknown): PlayerAvatarColors {
  const src = raw && typeof raw === 'object' ? (raw as Record<string, unknown>) : {};
  const pick = (key: keyof PlayerAvatarColors): string => {
    const v = src[key];
    return typeof v === 'string' && HEX_COLOR.test(v) ? v : DEFAULT_AVATAR_COLORS[key];
  };
  return {
    head: pick('head'),
    torso: pick('torso'),
    arms: pick('arms'),
    legs: pick('legs'),
  };
}

async function resolveAccountId(client: MinimalPgPool, username: string): Promise<string | null> {
  const res = await client.query(
    `SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1`,
    [username],
  );
  const id = res.rows[0]?.user_id;
  return typeof id === 'string' && id.length > 0 ? id : null;
}

export function threadKeyFor(userA: string, userB: string): string {
  return [userA.trim().toLowerCase(), userB.trim().toLowerCase()].sort().join('::');
}

/** Build a PlayerSource over any pool-compatible query runner (used by tests and Postgres). */
export function createPlayerSourceFromPool(getPool: () => Promise<MinimalPgPool>): PlayerSource {
  return {
    async getWallet(userId: string, limit = 50): Promise<PlayerWallet> {
      const client = await getPool();
      const account = userId.startsWith('player:') ? userId : `player:${userId}`;
      const balRes = await client.query(
        `SELECT COALESCE(SUM(delta), 0)::text AS balance
           FROM ledger_entries
          WHERE account = $1`,
        [account],
      );
      const txRes = await client.query(
        `SELECT id, delta, meta, created_at
           FROM ledger_entries
          WHERE account = $1
          ORDER BY id DESC
          LIMIT $2`,
        [account, limit],
      );
      return {
        balance: Number(balRes.rows[0]?.balance ?? 0),
        transactions: txRes.rows.map((row) => {
          const meta = row.meta && typeof row.meta === 'object' ? (row.meta as Record<string, unknown>) : {};
          const reason = typeof meta.reason === 'string' ? meta.reason : typeof meta.item_id === 'string' ? meta.item_id : 'ledger';
          return {
            id: String(row.id),
            delta: Number(row.delta),
            reason,
            at: iso(row.created_at),
          };
        }),
      };
    },

    async getFavorites(username: string): Promise<string[]> {
      const client = await getPool();
      const res = await client.query(
        `SELECT game_word
           FROM portal.player_favorites
          WHERE lower(username) = $1
          ORDER BY created_at DESC
          LIMIT 50`,
        [username.trim().toLowerCase()],
      );
      return res.rows.map((r) => String(r.game_word));
    },

    async setFavorite(
      username: string,
      word: string,
      action?: 'add' | 'remove',
    ): Promise<{ favorited: boolean; favorites: string[] }> {
      const client = await getPool();
      const me = username.trim().toLowerCase();
      const normalized = word.trim().toLowerCase();
      const current = await this.getFavorites(me);
      const exists = current.includes(normalized);
      const shouldAdd = action === 'add' ? true : action === 'remove' ? false : !exists;

      if (shouldAdd && !exists) {
        await client.query(
          `INSERT INTO portal.player_favorites (username, game_word)
           VALUES ($1, $2)
           ON CONFLICT (username, game_word) DO NOTHING`,
          [me, normalized],
        );
      } else if (!shouldAdd && exists) {
        await client.query(
          `DELETE FROM portal.player_favorites
            WHERE lower(username) = $1 AND game_word = $2`,
          [me, normalized],
        );
      }

      const favorites = await this.getFavorites(me);
      return { favorited: favorites.includes(normalized), favorites };
    },

    async listMessages(username: string, limit = 200): Promise<PlayerDirectMessage[]> {
      const client = await getPool();
      const me = username.trim().toLowerCase();
      const res = await client.query(
        `SELECT id, from_username, to_username, body, read, created_at
           FROM portal.direct_messages
          WHERE lower(from_username) = $1 OR lower(to_username) = $1
          ORDER BY created_at ASC
          LIMIT $2`,
        [me, limit],
      );
      return res.rows.map((row) => ({
        id: String(row.id),
        from: String(row.from_username),
        to: String(row.to_username),
        body: String(row.body),
        read: Boolean(row.read),
        at: iso(row.created_at),
      }));
    },

    async sendMessage(from: string, to: string, body: string): Promise<PlayerDirectMessage> {
      const client = await getPool();
      const id = `dm_${randomUUID().slice(0, 8)}`;
      const key = threadKeyFor(from, to);
      const res = await client.query(
        `INSERT INTO portal.direct_messages (id, thread_key, from_username, to_username, body, read)
         VALUES ($1, $2, $3, $4, $5, false)
         RETURNING id, from_username, to_username, body, read, created_at`,
        [id, key, from, to, body],
      );
      const row = res.rows[0];
      return {
        id: String(row.id),
        from: String(row.from_username),
        to: String(row.to_username),
        body: String(row.body),
        read: Boolean(row.read),
        at: iso(row.created_at),
      };
    },

    async countUnreadMessages(username: string): Promise<number> {
      const client = await getPool();
      const res = await client.query(
        `SELECT count(*)::text AS count
           FROM portal.direct_messages
          WHERE lower(to_username) = $1 AND read = false`,
        [username.trim().toLowerCase()],
      );
      return Number(res.rows[0]?.count ?? 0);
    },

    async markThreadRead(reader: string, peer: string): Promise<number> {
      const client = await getPool();
      const res = await client.query(
        `UPDATE portal.direct_messages
            SET read = true
          WHERE thread_key = $1 AND lower(to_username) = $2 AND read = false`,
        [threadKeyFor(reader, peer), reader.trim().toLowerCase()],
      );
      return res.rowCount ?? 0;
    },

    async listCommunities(viewerUsername: string | null, limit = 50): Promise<PlayerCommunity[]> {
      const client = await getPool();
      const viewer = viewerUsername ? viewerUsername.trim().toLowerCase() : '';
      const res = await client.query(
        `SELECT c.id,
                c.name,
                c.description,
                c.creator_username,
                c.icon_data_url,
                c.is_private,
                c.shout,
                c.created_at,
                (SELECT count(*) FROM portal.community_members m WHERE m.community_id = c.id) AS members,
                EXISTS (
                  SELECT 1 FROM portal.community_members m
                   WHERE m.community_id = c.id AND lower(m.username) = $1
                ) AS joined
           FROM portal.communities c
          ORDER BY c.created_at DESC
          LIMIT $2`,
        [viewer, limit],
      );
      return res.rows.map((row) => ({
        id: String(row.id),
        name: String(row.name),
        description: String(row.description ?? ''),
        owner: String(row.creator_username),
        members: Math.max(1, Number(row.members ?? 1)),
        joined: Boolean(row.joined),
        iconUrl: typeof row.icon_data_url === 'string' && row.icon_data_url ? row.icon_data_url : undefined,
        isPrivate: Boolean(row.is_private),
        shout: typeof row.shout === 'string' && row.shout ? row.shout : undefined,
        createdAt: iso(row.created_at),
      }));
    },

    async createCommunity(owner: string, name: string, description: string, iconUrl?: string): Promise<PlayerCommunity[]> {
      const client = await getPool();
      const id = `grp_${randomUUID().slice(0, 8)}`;
      await client.query(
        `INSERT INTO portal.communities (id, name, description, creator_username, icon_data_url)
         VALUES ($1, $2, $3, $4, $5)`,
        [id, name, description, owner, iconUrl ?? null],
      );
      await client.query(
        `INSERT INTO portal.community_members (community_id, username)
         VALUES ($1, $2)
         ON CONFLICT (community_id, username) DO NOTHING`,
        [id, owner.trim().toLowerCase()],
      );
      return this.listCommunities(owner);
    },

    async setCommunityMembership(username: string, communityId: string, join: boolean): Promise<PlayerCommunity[]> {
      const client = await getPool();
      if (join) {
        await client.query(
          `INSERT INTO portal.community_members (community_id, username)
           SELECT c.id, $2 FROM portal.communities c WHERE c.id = $1
           ON CONFLICT (community_id, username) DO NOTHING`,
          [communityId, username.trim().toLowerCase()],
        );
      } else {
        await client.query(
          `DELETE FROM portal.community_members
            WHERE community_id = $1 AND lower(username) = $2`,
          [communityId, username.trim().toLowerCase()],
        );
      }
      return this.listCommunities(username);
    },

    async listTickets(username: string, limit = 50): Promise<PlayerTicket[]> {
      const client = await getPool();
      const res = await client.query(
        `SELECT id, subject, category, message, status,
                contact_email, priority, platform, reference_url, screenshot_data_url,
                created_at
           FROM portal.support_tickets
          WHERE lower(username) = $1
          ORDER BY created_at DESC
          LIMIT $2`,
        [username.trim().toLowerCase(), limit],
      );
      return res.rows.map((row) => ({
        id: String(row.id),
        subject: String(row.subject),
        category: String(row.category),
        message: String(row.message),
        status: String(row.status),
        contactEmail: typeof row.contact_email === 'string' && row.contact_email ? row.contact_email : undefined,
        priority: typeof row.priority === 'string' && row.priority ? row.priority : 'normal',
        platform: typeof row.platform === 'string' && row.platform ? row.platform : 'web',
        referenceUrl: typeof row.reference_url === 'string' && row.reference_url ? row.reference_url : undefined,
        screenshotDataUrl: typeof row.screenshot_data_url === 'string' && row.screenshot_data_url ? row.screenshot_data_url : undefined,
        createdAt: iso(row.created_at),
      }));
    },

    async createTicket(
      input: CreatePlayerTicketInput,
    ): Promise<{ ticket: PlayerTicket; tickets: PlayerTicket[] }> {
      const client = await getPool();
      const id = `tkt_${randomUUID().slice(0, 8)}`;
      const res = await client.query(
        `INSERT INTO portal.support_tickets
           (id, username, subject, category, message, status,
            contact_email, priority, platform, reference_url, screenshot_data_url)
         VALUES ($1, $2, $3, $4, $5, 'open', $6, $7, $8, $9, $10)
         RETURNING id, subject, category, message, status,
                   contact_email, priority, platform, reference_url, screenshot_data_url,
                   created_at`,
        [
          id,
          input.username,
          input.subject,
          input.category,
          input.message,
          input.contactEmail ?? null,
          input.priority ?? 'normal',
          input.platform ?? 'web',
          input.referenceUrl ?? null,
          input.screenshotDataUrl ?? null,
        ],
      );
      const row = res.rows[0];
      const ticket: PlayerTicket = {
        id: String(row.id),
        subject: String(row.subject),
        category: String(row.category),
        message: String(row.message),
        status: String(row.status),
        contactEmail: typeof row.contact_email === 'string' && row.contact_email ? row.contact_email : undefined,
        priority: typeof row.priority === 'string' && row.priority ? row.priority : 'normal',
        platform: typeof row.platform === 'string' && row.platform ? row.platform : 'web',
        referenceUrl: typeof row.reference_url === 'string' && row.reference_url ? row.reference_url : undefined,
        screenshotDataUrl: typeof row.screenshot_data_url === 'string' && row.screenshot_data_url ? row.screenshot_data_url : undefined,
        createdAt: iso(row.created_at),
      };
      const tickets = await this.listTickets(input.username);
      return { ticket, tickets };
    },

    async listStudioKeys(ownerUid: string): Promise<PlayerStudioKeyMeta[]> {
      const client = await getPool();
      const res = await client.query(
        `SELECT id, owner_uid, label, prefix, scopes, created_at
           FROM portal.studio_api_keys
          WHERE lower(owner_uid) = $1 AND revoked_at IS NULL
          ORDER BY created_at DESC
          LIMIT 50`,
        [ownerUid.trim().toLowerCase()],
      );
      return res.rows.map((row) => ({
        id: String(row.id),
        owner: String(row.owner_uid),
        label: String(row.label),
        prefix: String(row.prefix),
        scopes: Array.isArray(row.scopes) ? row.scopes.filter((s): s is string => typeof s === 'string') : [],
        createdAt: iso(row.created_at),
      }));
    },

    async createStudioKey(
      ownerUid: string,
      label: string,
      scopes: string[],
    ): Promise<{ key: PlayerStudioKeyMeta; plaintextSecret: string; keys: PlayerStudioKeyMeta[] }> {
      const client = await getPool();
      const id = randomBytes(6).toString('hex');
      const plaintextSecret = `poko_dev_${randomBytes(18).toString('hex')}`;
      const prefix = plaintextSecret.slice(0, 8) + '…';
      const secretHash = createHash('sha256').update(plaintextSecret).digest('hex');
      const res = await client.query(
        `INSERT INTO portal.studio_api_keys (id, owner_uid, label, prefix, secret_hash, scopes)
         VALUES ($1, $2, $3, $4, $5, $6)
         RETURNING id, owner_uid, label, prefix, scopes, created_at`,
        [id, ownerUid.trim().toLowerCase(), label, prefix, secretHash, scopes],
      );
      const row = res.rows[0];
      const key: PlayerStudioKeyMeta = {
        id: String(row.id),
        owner: String(row.owner_uid),
        label: String(row.label),
        prefix: String(row.prefix),
        scopes: Array.isArray(row.scopes) ? row.scopes.filter((s): s is string => typeof s === 'string') : [],
        createdAt: iso(row.created_at),
      };
      const keys = await this.listStudioKeys(ownerUid);
      return { key, plaintextSecret, keys };
    },

    async revokeStudioKey(ownerUid: string, id: string): Promise<PlayerStudioKeyMeta[]> {
      const client = await getPool();
      await client.query(
        `UPDATE portal.studio_api_keys
            SET revoked_at = now()
          WHERE id = $1 AND lower(owner_uid) = $2 AND revoked_at IS NULL`,
        [id, ownerUid.trim().toLowerCase()],
      );
      return this.listStudioKeys(ownerUid);
    },

    async listFriends(username: string): Promise<PlayerFriend[]> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return [];
      const res = await client.query(
        `SELECT a.username AS friend_username, f.state, ps.avatar
           FROM pokox_friends f
           JOIN pokox_accounts a
             ON a.user_id = CASE WHEN f.user_id = $1 THEN f.friend_id ELSE f.user_id END
           LEFT JOIN portal.pokox_player_state ps
             ON ps.account_id = a.user_id
          WHERE (f.user_id = $1 OR f.friend_id = $1)
            AND f.state = 'accepted'
          ORDER BY f.created_at, a.username`,
        [myId],
      );
      const seen = new Set<string>();
      const out: PlayerFriend[] = [];
      for (const row of res.rows) {
        const name = typeof row.friend_username === 'string' ? row.friend_username : '';
        if (!name) continue;
        const key = name.toLowerCase();
        if (seen.has(key)) continue;
        seen.add(key);
        out.push({
          username: name,
          status: row.state === 'accepted' ? 'online' : 'offline',
          avatarColors: sanitizeColors(row.avatar),
        });
      }
      return out;
    },

    async listFriendRequests(username: string): Promise<{
      incoming: PlayerFriendRequest[];
      outgoing: PlayerFriendRequest[];
    }> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return { incoming: [], outgoing: [] };
      const [incomingRes, outgoingRes] = await Promise.all([
        client.query(
          `SELECT a.username, f.created_at, ps.avatar
             FROM pokox_friends f
             JOIN pokox_accounts a ON a.user_id = f.user_id
             LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
            WHERE f.friend_id = $1 AND f.state = 'pending'
            ORDER BY f.created_at DESC`,
          [myId],
        ),
        client.query(
          `SELECT a.username, f.created_at, ps.avatar
             FROM pokox_friends f
             JOIN pokox_accounts a ON a.user_id = f.friend_id
             LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
            WHERE f.user_id = $1 AND f.state = 'pending'
            ORDER BY f.created_at DESC`,
          [myId],
        ),
      ]);
      return {
        incoming: incomingRes.rows.map((r) => ({
          username: String(r.username),
          requestedAt: iso(r.created_at),
          avatarColors: sanitizeColors(r.avatar),
        })),
        outgoing: outgoingRes.rows.map((r) => ({
          username: String(r.username),
          requestedAt: iso(r.created_at),
          avatarColors: sanitizeColors(r.avatar),
        })),
      };
    },

    async addFriendRequest(username: string, target: string): Promise<AddFriendOutcome> {
      if (target.toLowerCase() === username.toLowerCase()) return 'self';
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return 'not_found';
      const targetId = await resolveAccountId(client, target);
      if (!targetId) return 'not_found';

      const existing = await client.query(
        `SELECT user_id, friend_id, state
           FROM pokox_friends
          WHERE (user_id = $1 AND friend_id = $2)
             OR (user_id = $2 AND friend_id = $1)
          LIMIT 1`,
        [myId, targetId],
      );
      if (existing.rows.length > 0) {
        const edge = existing.rows[0];
        if (edge.state === 'accepted' || edge.user_id === myId) return 'exists';
        await client.query(
          `UPDATE pokox_friends SET state = 'accepted' WHERE user_id = $1 AND friend_id = $2`,
          [targetId, myId],
        );
        return 'accepted';
      }

      const capRow = await client.query(
        `SELECT count(*)::text AS count FROM pokox_friends WHERE user_id = $1 OR friend_id = $1`,
        [myId],
      );
      if (Number(capRow.rows[0]?.count ?? '0') >= FRIEND_CAP) return 'limit';

      await client.query(
        `INSERT INTO pokox_friends (user_id, friend_id, state, source)
         VALUES ($1, $2, 'pending', 'portal')
         ON CONFLICT (user_id, friend_id) DO NOTHING`,
        [myId, targetId],
      );
      return 'pending';
    },

    async acceptFriendRequest(username: string, fromUsername: string): Promise<boolean> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return false;
      const res = await client.query(
        `UPDATE pokox_friends f
            SET state = 'accepted'
           FROM pokox_accounts a
          WHERE f.user_id = a.user_id
            AND f.friend_id = $1
            AND lower(a.username) = lower($2)
            AND f.state = 'pending'`,
        [myId, fromUsername],
      );
      return (res.rowCount ?? 0) > 0;
    },

    async declineFriendRequest(username: string, fromUsername: string): Promise<boolean> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return false;
      const res = await client.query(
        `DELETE FROM pokox_friends f
          USING pokox_accounts a
          WHERE f.user_id = a.user_id
            AND f.friend_id = $1
            AND lower(a.username) = lower($2)
            AND f.state = 'pending'`,
        [myId, fromUsername],
      );
      return (res.rowCount ?? 0) > 0;
    },

    async cancelFriendRequest(username: string, toUsername: string): Promise<boolean> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return false;
      const res = await client.query(
        `DELETE FROM pokox_friends f
          USING pokox_accounts a
          WHERE f.friend_id = a.user_id
            AND f.user_id = $1
            AND lower(a.username) = lower($2)
            AND f.state = 'pending'`,
        [myId, toUsername],
      );
      return (res.rowCount ?? 0) > 0;
    },

    async removeFriend(username: string, target: string): Promise<boolean> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return false;
      const res = await client.query(
        `DELETE FROM pokox_friends f
          USING pokox_accounts a
          WHERE ((f.user_id = $1 AND f.friend_id = a.user_id)
              OR (f.friend_id = $1 AND f.user_id = a.user_id))
            AND lower(a.username) = lower($2)`,
        [myId, target],
      );
      return (res.rowCount ?? 0) > 0;
    },

    async searchPlayers(viewerUsername: string, query: string): Promise<PlayerSearchMatch[]> {
      const client = await getPool();
      const myId = await resolveAccountId(client, viewerUsername);
      if (!myId) return [];
      const trimmed = query.trim();
      const pattern = trimmed.length > 0 ? `%${trimmed}%` : '%';
      const res = await client.query(
        `SELECT a.user_id,
                a.username,
                ps.avatar,
                f.user_id AS edge_user_id,
                f.state AS edge_state
           FROM pokox_accounts a
           LEFT JOIN portal.pokox_player_state ps
             ON ps.account_id = a.user_id
           LEFT JOIN pokox_friends f
             ON (f.user_id = $1 AND f.friend_id = a.user_id)
             OR (f.friend_id = $1 AND f.user_id = a.user_id)
          WHERE a.username IS NOT NULL
            AND a.username ILIKE $2
          ORDER BY (CASE WHEN lower(a.username) = lower($3) THEN 0 ELSE 1 END), a.username ASC
          LIMIT 20`,
        [myId, pattern, trimmed],
      );
      return res.rows.map((r) => {
        let relationship: PlayerRelationship = 'none';
        if (r.user_id === myId) {
          relationship = 'self';
        } else if (r.edge_state === 'accepted') {
          relationship = 'friends';
        } else if (r.edge_state === 'pending') {
          relationship = r.edge_user_id === myId ? 'outgoing' : 'incoming';
        }
        return {
          username: String(r.username),
          relationship,
          avatarColors: sanitizeColors(r.avatar),
        };
      });
    },

    async getPreferences(username: string): Promise<Record<string, unknown>> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return {};
      const res = await client.query(
        `SELECT preferences FROM portal.pokox_player_state WHERE account_id = $1 LIMIT 1`,
        [myId],
      );
      const raw = res.rows[0]?.preferences;
      return raw && typeof raw === 'object' && !Array.isArray(raw)
        ? (raw as Record<string, unknown>)
        : {};
    },

    async setPreferences(username: string, patch: Record<string, unknown>): Promise<Record<string, unknown>> {
      const client = await getPool();
      const myId = await resolveAccountId(client, username);
      if (!myId) return patch;
      const res = await client.query(
        `INSERT INTO portal.pokox_player_state (account_id, preferences, updated_at)
         VALUES ($1, $2::jsonb, now())
         ON CONFLICT (account_id) DO UPDATE
           SET preferences = COALESCE(portal.pokox_player_state.preferences, '{}'::jsonb) || $2::jsonb,
               updated_at = now()
         RETURNING preferences`,
        [myId, JSON.stringify(patch)],
      );
      const raw = res.rows[0]?.preferences;
      return raw && typeof raw === 'object' && !Array.isArray(raw)
        ? (raw as Record<string, unknown>)
        : patch;
    },

    async listExperiences(username: string): Promise<PlayerStudioExperience[]> {
      const client = await getPool();
      const res = await client.query(
        `SELECT id, owner_username, name, genre, visibility, description, visits, created_at, updated_at
           FROM portal.studio_experiences
          WHERE lower(owner_username) = $1
          ORDER BY updated_at DESC
          LIMIT 50`,
        [username.trim().toLowerCase()],
      );
      return res.rows.map((r) => ({
        id: String(r.id),
        owner: String(r.owner_username),
        name: String(r.name),
        genre: String(r.genre ?? 'Adventure'),
        visibility: r.visibility === 'public' ? 'public' : 'private',
        description: String(r.description ?? ''),
        visits: Number(r.visits ?? 0),
        createdAt: iso(r.created_at),
        updatedAt: iso(r.updated_at),
      }));
    },

    async createExperience(input: {
      owner: string;
      name: string;
      genre: string;
      visibility: 'public' | 'private';
      description: string;
    }): Promise<{ experience: PlayerStudioExperience; experiences: PlayerStudioExperience[] }> {
      const client = await getPool();
      const id = `exp_${randomUUID().slice(0, 8)}`;
      const res = await client.query(
        `INSERT INTO portal.studio_experiences (id, owner_username, name, genre, visibility, description)
         VALUES ($1, $2, $3, $4, $5, $6)
         RETURNING id, owner_username, name, genre, visibility, description, visits, created_at, updated_at`,
        [id, input.owner, input.name, input.genre, input.visibility, input.description],
      );
      const r = res.rows[0];
      const experience: PlayerStudioExperience = {
        id: String(r.id),
        owner: String(r.owner_username),
        name: String(r.name),
        genre: String(r.genre ?? 'Adventure'),
        visibility: r.visibility === 'public' ? 'public' : 'private',
        description: String(r.description ?? ''),
        visits: Number(r.visits ?? 0),
        createdAt: iso(r.created_at),
        updatedAt: iso(r.updated_at),
      };
      const experiences = await this.listExperiences(input.owner);
      return { experience, experiences };
    },

    async setExperienceVisibility(
      owner: string,
      id: string,
      visibility: 'public' | 'private',
    ): Promise<PlayerStudioExperience[]> {
      const client = await getPool();
      await client.query(
        `UPDATE portal.studio_experiences
            SET visibility = $3, updated_at = now()
          WHERE id = $1 AND lower(owner_username) = $2`,
        [id, owner.trim().toLowerCase(), visibility],
      );
      return this.listExperiences(owner);
    },

    async deleteExperience(owner: string, id: string): Promise<PlayerStudioExperience[]> {
      const client = await getPool();
      await client.query(
        `DELETE FROM portal.studio_experiences
          WHERE id = $1 AND lower(owner_username) = $2`,
        [id, owner.trim().toLowerCase()],
      );
      return this.listExperiences(owner);
    },
  };
}

/** Lazy Postgres PlayerSource mirroring createPgModerationSource(). */
export function createPgPlayerSource(uri: string): PlayerSource {
  let poolPromise: Promise<MinimalPgPool> | null = null;

  const pool = (): Promise<MinimalPgPool> => {
    if (poolPromise === null) {
      poolPromise = (async () => {
        const pgSpecifier = 'pg';
        const { Pool } = await import(pgSpecifier);
        return new Pool({
          connectionString: uri,
          max: 2,
          ssl: /sslmode=disable/.test(uri) ? undefined : { rejectUnauthorized: true },
        });
      })();
      poolPromise.catch(() => {
        poolPromise = null;
      });
    }
    return poolPromise;
  };

  return createPlayerSourceFromPool(pool);
}
