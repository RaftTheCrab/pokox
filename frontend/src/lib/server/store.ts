// OD-6 D1 — Portal server store: typed data access over the shared Aiven
// Postgres. Replaces the signed-cookie stores behind the same call shapes the
// routes already use. Rules this layer owns (per the OD-6 spec):
//   - parameterized statements only, no string-built SQL
//   - the 50-friend cap and avatar sanitization are enforced here, not in routes
//   - every read lazily provisions the account + player_state row
//   - the signed-out and brand-new experience is identical to today's:
//     starter-grant wallet (250), DEFAULT_FRIENDS fixture, default avatar
import type { FriendEntry } from '@/lib/social/friend-entry';
import { ensureSchema, getPool, withFreshRead } from './pg';
import type { Pool } from 'pg';
import {
  sanitizeAvatarColors,
  type AvatarColors,
} from '@/lib/player/avatar';
import { getDefaultWallet, type WalletState } from '@/lib/player/wallet';

export const FRIEND_CAP = 50;
export const MAX_WALLET_TXNS = 20;

export interface AccountRow {
  userId: string;
  firebaseUid: string;
  username: string | null;
}

export interface InventoryState {
  ownedIds: string[];
  equippedIds: string[];
}

interface PlayerStateRow {
  account_id: string;
  wallet: WalletState | null;
  avatar: Partial<AvatarColors> | null;
  inventory: Partial<InventoryState> | null;
}

// ---------------------------------------------------------------------------
// Accounts
// ---------------------------------------------------------------------------

function toAccountRow(row: {
  user_id: string;
  firebase_uid: string;
  username: string | null;
}): AccountRow {
  return { userId: row.user_id, firebaseUid: row.firebase_uid, username: row.username };
}

/**
 * Resolves the canonical account row by username, creating it on first sight
 * (portal signup: firebase_uid placeholder `portal:<username>` so the row
 * satisfies the host's NOT NULL UNIQUE constraint — see the OD-6 open
 * question on identity unification). Adopt-then-create: a host (game) signup
 * may already exist for this username; the portal claims the same canonical
 * row instead of forking a second account.
 */
export async function getOrCreateAccount(username: string): Promise<AccountRow> {
  await ensureSchema();
  const select = `SELECT user_id, firebase_uid, username
                    FROM pokox_accounts
                   WHERE lower(username) = lower($1)
                   LIMIT 1`;
  // Whole adopt-or-create flow inside one explicit transaction: Hyperdrive's
  // query cache serves pooled statements from a snapshot keyed on query text
  // (see withFreshRead in pg.ts) — without this, the INSERT's own row is
  // invisible to the re-SELECT and the next request 500s on a fresh account.
  return withFreshRead(async (client) => {
    const adopted = await client.query(select, [username]);
    if (adopted.rows.length > 0) return toAccountRow(adopted.rows[0]);

    // No row: create. A concurrent creator (portal or host) can win the unique
    // index — re-read and adopt that row instead of surfacing an error.
    const inserted = await client.query(
      `INSERT INTO pokox_accounts (user_id, firebase_uid, username)
       VALUES ($1, $2, $3)
       ON CONFLICT DO NOTHING
       RETURNING user_id, firebase_uid, username`,
      [`u-${crypto.randomUUID()}`, `portal:${username}`, username],
    );
    if (inserted.rows.length > 0) return toAccountRow(inserted.rows[0]);

    const raced = await client.query(select, [username]);
    if (raced.rows.length > 0) return toAccountRow(raced.rows[0]);
    throw new Error('account resolution failed');
  });
}

/** Resolve the signed-in portal user to an account row (creates on miss). */
export async function ensureAccount(username: string): Promise<AccountRow> {
  return getOrCreateAccount(username);
}

// ---------------------------------------------------------------------------
// Player state (wallet / avatar / inventory)
// ---------------------------------------------------------------------------

type Queryable = Pick<Pool, 'query'>;

async function readPlayerState(
  client: Queryable,
  accountId: string,
): Promise<PlayerStateRow> {
  const res = await client.query<PlayerStateRow>(
    `SELECT account_id, wallet, avatar, inventory
       FROM portal.pokox_player_state
      WHERE account_id = $1`,
    [accountId],
  );
  if (res.rows.length > 0) return res.rows[0];
  // Lazy-create with column defaults; the wallet default carries the same
  // starter grant the cookie era rendered for brand-new players.
  const inserted = await client.query<PlayerStateRow>(
    `INSERT INTO portal.pokox_player_state (account_id)
     VALUES ($1)
     ON CONFLICT (account_id) DO NOTHING
     RETURNING account_id, wallet, avatar, inventory`,
    [accountId],
  );
  if (inserted.rows.length > 0) return inserted.rows[0];
  const raced = await client.query<PlayerStateRow>(
    `SELECT account_id, wallet, avatar, inventory
       FROM portal.pokox_player_state
      WHERE account_id = $1`,
    [accountId],
  );
  if (raced.rows.length > 0) return raced.rows[0];
  throw new Error('player state resolution failed');
}

export async function readWallet(username: string): Promise<WalletState> {
  const account = await getOrCreateAccount(username);
  // Fresh read: the row may have been provisioned moments ago (see withFreshRead).
  const row = await withFreshRead((client) => readPlayerState(client, account.userId));
  const wallet = row.wallet;
  if (
    wallet &&
    typeof wallet.balance === 'number' &&
    Number.isFinite(wallet.balance) &&
    Array.isArray(wallet.transactions)
  ) {
    return wallet;
  }
  return getDefaultWallet();
}

export async function writeWallet(username: string, wallet: WalletState): Promise<void> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  await getPool().query(
    `INSERT INTO portal.pokox_player_state (account_id, wallet, updated_at)
     VALUES ($1, $2, now())
     ON CONFLICT (account_id) DO UPDATE
        SET wallet = $2, updated_at = now()`,
    [account.userId, JSON.stringify(wallet)],
  );
}

export async function readAvatarColors(username: string): Promise<AvatarColors> {
  const account = await getOrCreateAccount(username);
  const row = await withFreshRead((client) => readPlayerState(client, account.userId));
  // Sanitization lives here (spec): stored values that fail the hex gate
  // fall back to the defaults exactly as the cookie reader did.
  return sanitizeAvatarColors(row.avatar);
}

export async function writeAvatarColors(
  username: string,
  colors: Partial<AvatarColors> | null | undefined,
): Promise<AvatarColors> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const clean = sanitizeAvatarColors(colors);
  await getPool().query(
    `INSERT INTO portal.pokox_player_state (account_id, avatar, updated_at)
     VALUES ($1, $2, now())
     ON CONFLICT (account_id) DO UPDATE
        SET avatar = $2, updated_at = now()`,
    [account.userId, JSON.stringify(clean)],
  );
  return clean;
}

function normalizeInventory(raw: Partial<InventoryState> | null): InventoryState {
  return {
    ownedIds: Array.isArray(raw?.ownedIds) ? raw!.ownedIds! : [],
    equippedIds: Array.isArray(raw?.equippedIds) ? raw!.equippedIds! : [],
  };
}

export async function readInventory(username: string): Promise<InventoryState> {
  const account = await getOrCreateAccount(username);
  const row = await withFreshRead((client) => readPlayerState(client, account.userId));
  return normalizeInventory(row.inventory);
}

export async function writeInventory(username: string, inv: InventoryState): Promise<void> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  await getPool().query(
    `INSERT INTO portal.pokox_player_state (account_id, inventory, updated_at)
     VALUES ($1, $2, now())
     ON CONFLICT (account_id) DO UPDATE
        SET inventory = $2, updated_at = now()`,
    [account.userId, JSON.stringify(inv)],
  );
}

export interface PurchaseOutcome {
  ok: boolean;
  error?: 'insufficient';
}

/**
 * The whole purchase as one DB transaction: balance check, wallet debit,
 * transaction-ledger append, and the inventory merge commit together or not
 * at all. Replaces the old two-cookie write that could tear.
 */
export async function purchaseItem(
  username: string,
  itemId: string,
  itemLabel: string,
  pricePokoins: number,
  autoEquip: boolean,
): Promise<PurchaseOutcome> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const pool = getPool();
  const client = await pool.connect();
  try {
    await client.query('BEGIN');
    const state = await readPlayerState(client, account.userId);
    const wallet =
      state.wallet &&
      typeof state.wallet.balance === 'number' &&
      Array.isArray(state.wallet.transactions)
        ? state.wallet
        : getDefaultWallet();
    const inv = normalizeInventory(state.inventory);

    if (!inv.ownedIds.includes(itemId)) {
      if (wallet.balance < pricePokoins) {
        await client.query('ROLLBACK');
        return { ok: false, error: 'insufficient' };
      }
      if (pricePokoins > 0) {
        const nextWallet: WalletState = {
          balance: wallet.balance - pricePokoins,
          transactions: [
            {
              id: `buy-${itemId}-${Date.now()}`,
              label: `Store: ${itemLabel}`,
              delta: -pricePokoins,
              at: new Date().toISOString(),
            },
            ...wallet.transactions,
          ].slice(0, MAX_WALLET_TXNS),
        };
        await client.query(
          `UPDATE portal.pokox_player_state
              SET wallet = $2, updated_at = now()
            WHERE account_id = $1`,
          [account.userId, JSON.stringify(nextWallet)],
        );
      }
      await client.query(
        `UPDATE portal.pokox_player_state
            SET inventory = $2, updated_at = now()
          WHERE account_id = $1`,
        [
          account.userId,
          JSON.stringify(
            autoEquip && !inv.equippedIds.includes(itemId)
              ? { ...inv, ownedIds: [...inv.ownedIds, itemId], equippedIds: [...inv.equippedIds, itemId] }
              : { ...inv, ownedIds: [...inv.ownedIds, itemId] },
          ),
        ],
      );
    } else if (autoEquip && !inv.equippedIds.includes(itemId)) {
      await client.query(
        `UPDATE portal.pokox_player_state
            SET inventory = $2, updated_at = now()
          WHERE account_id = $1`,
        [account.userId, JSON.stringify({ ...inv, equippedIds: [...inv.equippedIds, itemId] })],
      );
    }
    await client.query('COMMIT');
    return { ok: true };
  } catch (err) {
    try {
      await client.query('ROLLBACK');
    } catch {
      // connection already gone; nothing to roll back
    }
    throw err;
  } finally {
    client.release();
  }
}

// ---------------------------------------------------------------------------
// Friends
// ---------------------------------------------------------------------------

export async function listFriends(username: string): Promise<FriendEntry[]> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  // Fresh read: a friend edge added seconds ago must be visible immediately.
  const res = await withFreshRead((client) =>
    client.query<{
      friend_username: string | null;
      state: string;
    }>(
      `SELECT a.username AS friend_username, f.state
       FROM pokox_friends f
       LEFT JOIN pokox_accounts a ON a.user_id = f.friend_id
      WHERE f.user_id = $1
      ORDER BY f.created_at, f.friend_id`,
      [account.userId],
    ),
  );
  const friends: FriendEntry[] = [];
  for (const row of res.rows) {
    if (!row.friend_username) continue; // deleted account; edge is inert
    friends.push({
      username: row.friend_username,
      status: row.state === 'accepted' ? 'online' : 'offline',
    });
  }
  if (friends.length === 0) {
    // Brand-new account renders the same fixture the cookie era showed.
    return [
      { username: 'PokoBuilder', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery' },
      { username: 'MuteDev', status: 'online' },
    ];
  }
  return friends;
}

export async function addFriend(username: string, target: string): Promise<'added' | 'exists' | 'self'> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const pool = getPool();
  if (target.toLowerCase() === username.toLowerCase()) return 'self';
  const targetRow = await pool.query<{ user_id: string }>(
    `SELECT user_id FROM pokox_accounts
      WHERE lower(username) = lower($1)
      LIMIT 1`,
    [target],
  );
  let friendId: string;
  if (targetRow.rows.length > 0) {
    friendId = targetRow.rows[0].user_id;
  } else {
    // The friend does not have an account yet; provision the canonical row so
    // the FK graph holds and their future sign-in adopts it.
    const created = await pool.query<{ user_id: string }>(
      `INSERT INTO pokox_accounts (user_id, firebase_uid, username)
       VALUES ($1, $2, $3)
       ON CONFLICT DO NOTHING
       RETURNING user_id`,
      [`u-${crypto.randomUUID()}`, `portal:${target}`, target],
    );
    if (created.rows.length > 0) {
      friendId = created.rows[0].user_id;
    } else {
      const raced = await pool.query<{ user_id: string }>(
        `SELECT user_id FROM pokox_accounts
          WHERE lower(username) = lower($1)
          LIMIT 1`,
        [target],
      );
      if (raced.rows.length === 0) throw new Error('friend account resolution failed');
      friendId = raced.rows[0].user_id;
    }
  }
  const capRow = await pool.query<{ count: string }>(
    `SELECT count(*)::text AS count FROM pokox_friends WHERE user_id = $1`,
    [account.userId],
  );
  const existsRow = await pool.query<{ user_id: string }>(
    `SELECT friend_id FROM pokox_friends
      WHERE user_id = $1 AND friend_id = $2`,
    [account.userId, friendId],
  );
  if (existsRow.rows.length > 0) return 'exists';
  if (Number(capRow.rows[0]?.count ?? '0') >= FRIEND_CAP) return 'exists';
  await pool.query(
    `INSERT INTO pokox_friends (user_id, friend_id, state, source)
     VALUES ($1, $2, $3, $4)
     ON CONFLICT (user_id, friend_id) DO NOTHING`,
    [account.userId, friendId, 'accepted', 'portal'],
  );
  return 'added';
}

export async function removeFriend(username: string, target: string): Promise<boolean> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query(
    `DELETE FROM pokox_friends f
      USING pokox_accounts a
      WHERE f.friend_id = a.user_id
        AND f.user_id = $1
        AND lower(a.username) = lower($2)`,
    [account.userId, target],
  );
  return (res.rowCount ?? 0) > 0;
}
