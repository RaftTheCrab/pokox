// Persistent BFF store backed by portal migration 0007.
// All statements are parameterized and freshness-critical reads run inside
// withFreshRead() (Hyperdrive snapshot protection).
import { createHash, randomUUID } from 'node:crypto';
import { ensureSchema, getPool, withFreshRead } from './pg';
import { threadKeyFor, type StoredDirectMessage } from './messages-store';

/** True when a Postgres DSN (or Cloudflare Hyperdrive binding) is available. */
export function isPgConfigured(): boolean {
  if (typeof process !== 'undefined' && process.env?.POKOX_PG_URI) {
    return process.env.POKOX_PG_URI.length > 0;
  }
  try {
    getPool();
    return true;
  } catch {
    return false;
  }
}

interface DmRow {
  id: string;
  from_username: string;
  to_username: string;
  body: string;
  read: boolean;
  created_at: Date | string;
}

function mapDmRow(row: DmRow): StoredDirectMessage {
  return {
    id: row.id,
    from: row.from_username,
    to: row.to_username,
    body: row.body,
    read: Boolean(row.read),
    at: row.created_at instanceof Date ? row.created_at.toISOString() : String(row.created_at),
  };
}

export async function pgListMessagesForUser(username: string): Promise<StoredDirectMessage[]> {
  await ensureSchema();
  const me = username.trim().toLowerCase();
  return withFreshRead(async (client) => {
    const res = await client.query<DmRow>(
      `SELECT id, from_username, to_username, body, read, created_at
       FROM portal.direct_messages
       WHERE lower(from_username) = $1 OR lower(to_username) = $1
       ORDER BY created_at ASC
       LIMIT 200`,
      [me],
    );
    return res.rows.map(mapDmRow);
  });
}

export async function pgListThreadMessages(userA: string, userB: string): Promise<StoredDirectMessage[]> {
  await ensureSchema();
  const key = threadKeyFor(userA, userB);
  return withFreshRead(async (client) => {
    const res = await client.query<DmRow>(
      `SELECT id, from_username, to_username, body, read, created_at
       FROM portal.direct_messages
       WHERE thread_key = $1
       ORDER BY created_at ASC
       LIMIT 100`,
      [key],
    );
    return res.rows.map(mapDmRow);
  });
}

export async function pgAppendDirectMessage(
  from: string,
  to: string,
  body: string,
): Promise<StoredDirectMessage> {
  await ensureSchema();
  const id = `dm_${randomUUID().slice(0, 8)}`;
  const key = threadKeyFor(from, to);
  const res = await getPool().query<DmRow>(
    `INSERT INTO portal.direct_messages (id, thread_key, from_username, to_username, body, read)
     VALUES ($1, $2, $3, $4, $5, false)
     RETURNING id, from_username, to_username, body, read, created_at`,
    [id, key, from, to, body],
  );
  return mapDmRow(res.rows[0]);
}

export async function pgMarkThreadRead(reader: string, peer: string): Promise<number> {
  await ensureSchema();
  const key = threadKeyFor(reader, peer);
  const me = reader.trim().toLowerCase();
  const res = await getPool().query(
    `UPDATE portal.direct_messages
     SET read = true
     WHERE thread_key = $1 AND lower(to_username) = $2 AND read = false`,
    [key, me],
  );
  return res.rowCount ?? 0;
}

export async function pgCountUnreadForUser(username: string): Promise<number> {
  await ensureSchema();
  const me = username.trim().toLowerCase();
  return withFreshRead(async (client) => {
    const res = await client.query<{ count: string }>(
      `SELECT count(*)::text AS count
       FROM portal.direct_messages
       WHERE lower(to_username) = $1 AND read = false`,
      [me],
    );
    return Number(res.rows[0]?.count ?? 0);
  });
}

// ---------------------------------------------------------------------------
// Communities (portal.communities + portal.community_members)
// ---------------------------------------------------------------------------

export interface PgCommunityEntry {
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

interface CommunityRow {
  id: string;
  name: string;
  description: string;
  creator_username: string;
  members: string | number;
  joined: boolean;
  icon_data_url?: string | null;
  is_private?: boolean | null;
  shout?: string | null;
  created_at: Date | string;
}

function mapCommunityRow(row: CommunityRow): PgCommunityEntry {
  return {
    id: row.id,
    name: row.name,
    description: row.description,
    owner: row.creator_username,
    members: Math.max(1, Number(row.members ?? 1)),
    joined: Boolean(row.joined),
    iconUrl: row.icon_data_url || undefined,
    isPrivate: Boolean(row.is_private),
    shout: row.shout || undefined,
    createdAt: row.created_at instanceof Date ? row.created_at.toISOString() : String(row.created_at),
  };
}

export async function pgListCommunities(viewerUsername: string | null): Promise<PgCommunityEntry[]> {
  await ensureSchema();
  const viewer = viewerUsername ? viewerUsername.trim().toLowerCase() : '';
  return withFreshRead(async (client) => {
    const res = await client.query<CommunityRow>(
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
       LIMIT 50`,
      [viewer],
    );
    return res.rows.map(mapCommunityRow);
  });
}

export async function pgCreateCommunity(
  owner: string,
  name: string,
  description: string,
  iconUrl?: string,
): Promise<PgCommunityEntry[]> {
  await ensureSchema();
  const id = `grp_${randomUUID().slice(0, 8)}`;
  const pool = getPool();
  const client = await pool.connect();
  try {
    await client.query('BEGIN');
    await client.query(
      `INSERT INTO portal.communities (id, name, description, creator_username, icon_data_url)
       VALUES ($1, $2, $3, $4, $5)`,
      [id, name, description, owner, iconUrl ?? null],
    );
    await client.query(
      `INSERT INTO portal.community_members (community_id, username)
       VALUES ($1, $2)
       ON CONFLICT (community_id, username) DO NOTHING`,
      [id, owner],
    );
    await client.query('COMMIT');
  } catch (err) {
    try {
      await client.query('ROLLBACK');
    } catch {
      // ignore
    }
    throw err;
  } finally {
    client.release();
  }
  return pgListCommunities(owner);
}

export async function pgUpdateCommunityIcon(
  owner: string,
  communityId: string,
  iconUrl: string | null,
): Promise<PgCommunityEntry[]> {
  await ensureSchema();
  await getPool().query(
    `UPDATE portal.communities
        SET icon_data_url = $3
      WHERE id = $1 AND lower(creator_username) = lower($2)`,
    [communityId, owner, iconUrl],
  );
  return pgListCommunities(owner);
}

export async function pgSetCommunityMembership(
  username: string,
  communityId: string,
  join: boolean,
): Promise<PgCommunityEntry[]> {
  await ensureSchema();
  if (join) {
    await getPool().query(
      `INSERT INTO portal.community_members (community_id, username)
       SELECT c.id, $2 FROM portal.communities c WHERE c.id = $1
       ON CONFLICT (community_id, username) DO NOTHING`,
      [communityId, username],
    );
  } else {
    await getPool().query(
      `DELETE FROM portal.community_members
       WHERE community_id = $1 AND lower(username) = $2`,
      [communityId, username.trim().toLowerCase()],
    );
  }
  return pgListCommunities(username);
}

// ---------------------------------------------------------------------------
// Support Tickets (portal.support_tickets)
// ---------------------------------------------------------------------------

export interface PgSupportTicket {
  id: string;
  subject: string;
  category: 'account' | 'safety' | 'bug' | 'publishing' | 'billing';
  message: string;
  status: 'open';
  contactEmail?: string;
  priority?: 'low' | 'normal' | 'high' | 'urgent';
  platform?: 'web' | 'windows' | 'macos' | 'linux' | 'studio';
  referenceUrl?: string;
  screenshotDataUrl?: string;
  createdAt: string;
}

interface TicketRow {
  id: string;
  subject: string;
  category: string;
  message: string;
  status: string;
  contact_email?: string | null;
  priority?: string | null;
  platform?: string | null;
  reference_url?: string | null;
  screenshot_data_url?: string | null;
  created_at: Date | string;
}

function mapTicketRow(row: TicketRow): PgSupportTicket {
  return {
    id: row.id,
    subject: row.subject,
    category: row.category as PgSupportTicket['category'],
    message: row.message,
    status: 'open',
    contactEmail: row.contact_email || undefined,
    priority: (row.priority as PgSupportTicket['priority']) || 'normal',
    platform: (row.platform as PgSupportTicket['platform']) || 'web',
    referenceUrl: row.reference_url || undefined,
    screenshotDataUrl: row.screenshot_data_url || undefined,
    createdAt: row.created_at instanceof Date ? row.created_at.toISOString() : String(row.created_at),
  };
}

export async function pgListTicketsForUser(username: string): Promise<PgSupportTicket[]> {
  await ensureSchema();
  const me = username.trim().toLowerCase();
  return withFreshRead(async (client) => {
    const res = await client.query<TicketRow>(
      `SELECT id, subject, category, message, status,
              contact_email, priority, platform, reference_url, screenshot_data_url,
              created_at
       FROM portal.support_tickets
       WHERE lower(username) = $1
       ORDER BY created_at DESC
       LIMIT 50`,
      [me],
    );
    return res.rows.map(mapTicketRow);
  });
}

export async function pgCreateTicket(
  username: string,
  subject: string,
  category: PgSupportTicket['category'],
  message: string,
  extras?: {
    contactEmail?: string;
    priority?: PgSupportTicket['priority'];
    platform?: PgSupportTicket['platform'];
    referenceUrl?: string;
    screenshotDataUrl?: string;
  },
): Promise<{ ticket: PgSupportTicket; tickets: PgSupportTicket[] }> {
  await ensureSchema();
  const id = `tkt_${randomUUID().slice(0, 8)}`;
  const res = await getPool().query<TicketRow>(
    `INSERT INTO portal.support_tickets
       (id, username, subject, category, message, status,
        contact_email, priority, platform, reference_url, screenshot_data_url)
     VALUES ($1, $2, $3, $4, $5, 'open', $6, $7, $8, $9, $10)
     RETURNING id, subject, category, message, status,
               contact_email, priority, platform, reference_url, screenshot_data_url,
               created_at`,
    [
      id,
      username,
      subject,
      category,
      message,
      extras?.contactEmail ?? null,
      extras?.priority ?? 'normal',
      extras?.platform ?? 'web',
      extras?.referenceUrl ?? null,
      extras?.screenshotDataUrl ?? null,
    ],
  );
  const ticket = mapTicketRow(res.rows[0]);
  const tickets = await pgListTicketsForUser(username);
  return { ticket, tickets };
}

// ---------------------------------------------------------------------------
// Player Favorites (portal.player_favorites)
// ---------------------------------------------------------------------------

export async function pgListFavoritesForUser(username: string): Promise<string[]> {
  await ensureSchema();
  const me = username.trim().toLowerCase();
  return withFreshRead(async (client) => {
    const res = await client.query<{ game_word: string }>(
      `SELECT game_word
       FROM portal.player_favorites
       WHERE lower(username) = $1
       ORDER BY created_at DESC
       LIMIT 50`,
      [me],
    );
    return res.rows.map((r) => r.game_word);
  });
}

export async function pgSetFavorite(
  username: string,
  word: string,
  action?: 'add' | 'remove',
): Promise<{ favorited: boolean; favorites: string[] }> {
  await ensureSchema();
  const me = username.trim().toLowerCase();
  const normalized = word.trim().toLowerCase();
  const current = await pgListFavoritesForUser(me);
  const exists = current.includes(normalized);
  const shouldAdd = action === 'add' ? true : action === 'remove' ? false : !exists;

  if (shouldAdd && !exists) {
    await getPool().query(
      `INSERT INTO portal.player_favorites (username, game_word)
       VALUES ($1, $2)
       ON CONFLICT (username, game_word) DO NOTHING`,
      [me, normalized],
    );
  } else if (!shouldAdd && exists) {
    await getPool().query(
      `DELETE FROM portal.player_favorites
       WHERE lower(username) = $1 AND game_word = $2`,
      [me, normalized],
    );
  }
  const favorites = await pgListFavoritesForUser(me);
  return { favorited: favorites.includes(normalized), favorites };
}

// ---------------------------------------------------------------------------
// Studio API Keys (portal.studio_api_keys — migration 0008)
// Plaintext secrets are NEVER stored; only SHA-256 hex digest is persisted.
// ---------------------------------------------------------------------------

export interface PgStudioKeyMeta {
  id: string;
  label: string;
  prefix: string;
  scopes: string[];
  createdAt: string;
  owner: string;
}

interface StudioKeyRow {
  id: string;
  owner_uid: string;
  label: string;
  prefix: string;
  scopes: string[];
  created_at: Date | string;
}

function mapStudioKeyRow(row: StudioKeyRow): PgStudioKeyMeta {
  return {
    id: row.id,
    owner: row.owner_uid,
    label: row.label,
    prefix: row.prefix,
    scopes: Array.isArray(row.scopes) ? row.scopes : [],
    createdAt: row.created_at instanceof Date ? row.created_at.toISOString() : String(row.created_at),
  };
}

export function hashStudioApiSecret(rawSecret: string): string {
  return createHash('sha256').update(rawSecret).digest('hex');
}

export async function pgListStudioKeys(ownerUid: string): Promise<PgStudioKeyMeta[]> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const res = await client.query<StudioKeyRow>(
      `SELECT id, owner_uid, label, prefix, scopes, created_at
       FROM portal.studio_api_keys
       WHERE lower(owner_uid) = $1 AND revoked_at IS NULL
       ORDER BY created_at DESC
       LIMIT 50`,
      [ownerUid.trim().toLowerCase()],
    );
    return res.rows.map(mapStudioKeyRow);
  });
}

export async function pgCreateStudioKey(
  id: string,
  ownerUid: string,
  label: string,
  prefix: string,
  rawSecret: string,
  scopes: string[],
): Promise<{ key: PgStudioKeyMeta; keys: PgStudioKeyMeta[] }> {
  await ensureSchema();
  const secretHash = hashStudioApiSecret(rawSecret);
  const res = await getPool().query<StudioKeyRow>(
    `INSERT INTO portal.studio_api_keys (id, owner_uid, label, prefix, secret_hash, scopes)
     VALUES ($1, $2, $3, $4, $5, $6)
     RETURNING id, owner_uid, label, prefix, scopes, created_at`,
    [id, ownerUid.trim().toLowerCase(), label, prefix, secretHash, scopes],
  );
  const key = mapStudioKeyRow(res.rows[0]);
  const keys = await pgListStudioKeys(ownerUid);
  return { key, keys };
}

export async function pgRevokeStudioKey(ownerUid: string, id: string): Promise<PgStudioKeyMeta[]> {
  await ensureSchema();
  await getPool().query(
    `UPDATE portal.studio_api_keys
     SET revoked_at = now()
     WHERE id = $1 AND lower(owner_uid) = $2 AND revoked_at IS NULL`,
    [id, ownerUid.trim().toLowerCase()],
  );
  return pgListStudioKeys(ownerUid);
}
