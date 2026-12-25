// OD-1 D3 — Player notifications: real-but-minimal. The portal emits
// favorite and friend events only (spec locked decision: no digests, no
// email, no preferences UI). All statements are parameterized; the store
// never reads or writes host-owned tables beyond resolving the signed-in
// user's own account row.
import { ensureSchema, withFreshRead } from './pg';

export type NotificationType = 'favorite' | 'friend';

export interface NotificationEvent {
  /** The recipient's portal username — resolved to the account row here. */
  recipientUsername: string;
  type: NotificationType;
  /** Small display payload: actor name, game word/title, etc. */
  payload: Record<string, string>;
}

export interface NotificationRow {
  id: string;
  type: NotificationType;
  payload: Record<string, string>;
  readAt: string | null;
  createdAt: string;
}

interface DbNotificationRow {
  id: string;
  type: string;
  payload: unknown;
  read_at: Date | null;
  created_at: Date;
}

/** Casts a stored payload to the display shape; malformed JSON degrades to {}. */
function toPayload(value: unknown): Record<string, string> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) return {};
  const out: Record<string, string> = {};
  for (const [key, item] of Object.entries(value as Record<string, unknown>)) {
    if (typeof item === 'string') out[key] = item;
  }
  return out;
}

function toNotificationRow(row: DbNotificationRow): NotificationRow {
  return {
    id: String(row.id),
    type: row.type === 'friend' ? 'friend' : 'favorite',
    payload: toPayload(row.payload),
    readAt: row.read_at ? row.read_at.toISOString() : null,
    createdAt: row.created_at.toISOString(),
  };
}

/**
 * Persists one notification event for the recipient. Throws on
 * infrastructure failure; emission points treat a failed bell write as
 * non-fatal (the player action itself still succeeds) and surface the error
 * to logs.
 */
export async function recordNotification(event: NotificationEvent): Promise<void> {
  await ensureSchema();
  await withFreshRead(async (client) => {
    // The recipient's canonical account row must exist — it does for every
    // signed-in user (created on first sign-in) and for every friend-add
    // target (provisioned by addFriend). A missing row means the recipient
    // is not a real account; the event has nowhere honest to land.
    const account = await client.query<{ user_id: string }>(
      'SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1',
      [event.recipientUsername],
    );
    if (account.rows.length === 0) {
      throw new Error(`notification recipient account not found: ${event.recipientUsername}`);
    }
    await client.query(
      'INSERT INTO portal.notifications (account_id, type, payload) VALUES ($1, $2, $3)',
      [account.rows[0].user_id, event.type, JSON.stringify(event.payload)],
    );
  });
}

/** The signed-in player's notifications, newest-first, capped at 50. */
export async function listNotifications(username: string): Promise<NotificationRow[]> {
  await ensureSchema();
  const res = await withFreshRead(async (client) => {
    const account = await client.query<{ user_id: string }>(
      'SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1',
      [username],
    );
    if (account.rows.length === 0) {
      return client.query<DbNotificationRow>(
        `SELECT id, type, payload, read_at, created_at
           FROM portal.notifications
          WHERE account_id = ''
          ORDER BY created_at DESC, id DESC
          LIMIT 50`,
        [],
      );
    }
    return client.query<DbNotificationRow>(
      `SELECT id, type, payload, read_at, created_at
         FROM portal.notifications
        WHERE account_id = $1
        ORDER BY created_at DESC, id DESC
        LIMIT 50`,
      [account.rows[0].user_id],
    );
  });
  return res.rows.map(toNotificationRow);
}

/** Unread count for the bell badge; 0 for an account with no rows. */
export async function countUnreadNotifications(username: string): Promise<number> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const account = await client.query<{ user_id: string }>(
      'SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1',
      [username],
    );
    if (account.rows.length === 0) return 0;
    const res = await client.query<{ count: string }>(
      'SELECT count(*)::text AS count FROM portal.notifications WHERE account_id = $1 AND read_at IS NULL',
      [account.rows[0].user_id],
    );
    return Number(res.rows[0]?.count ?? '0');
  });
}

/**
 * Marks every unread notification for the player as read (the bell panel's
 * "mark all read" is the only read path this build ships). Returns the
 * number of rows that flipped.
 */
export async function markAllNotificationsRead(username: string): Promise<number> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const account = await client.query<{ user_id: string }>(
      'SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1',
      [username],
    );
    if (account.rows.length === 0) return 0;
    const res = await client.query(
      `UPDATE portal.notifications
          SET read_at = now()
        WHERE account_id = $1 AND read_at IS NULL`,
      [account.rows[0].user_id],
    );
    return res.rowCount ?? 0;
  });
}
