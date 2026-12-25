// OD-6 D1 — Portal server store: typed data access over the shared Aiven
// Postgres. Replaces the signed-cookie stores behind the same call shapes the
// routes already use. Rules this layer owns (per the OD-6 spec):
//   - parameterized statements only, no string-built SQL
//   - the 50-friend cap and avatar sanitization are enforced here, not in routes
//   - every read lazily provisions the account + player_state row
//   - the signed-out and brand-new experience is identical to today's:
//     starter-grant wallet (250), DEFAULT_FRIENDS fixture, default avatar
// OD-4 P5 D1 — wallet cutover: value lives only in the conserved ledger.
// readWallet is a view over ledger_entries (balance = SUM(delta)); ownership
// re-derives from asset_buy rows; the JSONB wallet column is never written or
// trusted again (equipped/avatar stay presentation state). Purchases post
// whole balanced asset_buy transactions through ./ledger with GAME-08/C1
// refusal parity before any Pokoins move.
import type {
  FriendEntry,
  FriendRequestEntry,
  PlayerRelationship,
  PlayerSearchResult,
} from '@/lib/social/friend-entry';
import { ensureSchema, getPool, withFreshRead, withSerializableWrite } from './pg';
import type { Pool, PoolClient } from 'pg';
import {
  sanitizeAvatarColors,
  type AvatarColors,
} from '@/lib/player/avatar';
import type { WalletState } from '@/lib/player/wallet';
import {
  buildAssetBuy,
  buildLegacyMint,
  buildStarterGrant,
  catalogueItem,
  developerAccountName,
  ensureEconomySchema,
  hasAnyLedgerRows,
  ledgerBalance,
  ledgerTransactions,
  ownedItemIds,
  ownsItem,
  playerAccountName,
  postLedgerTransaction,
} from './ledger';
import { validLegacyBalance } from './wallet-migration';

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
  return (await ensurePlayerState(client, accountId)).row;
}

/**
 * Lazy-create with column defaults, tracking whether the row was just born:
 * only a brand-new row may claim the starter grant. The column default's
 * starter-shaped wallet JSON on a lazily-created row is never treated as a
 * legacy balance — pre-cutover wallets are the rows that existed before the
 * ledger did.
 */
async function ensurePlayerState(
  client: Queryable,
  accountId: string,
): Promise<{ row: PlayerStateRow; created: boolean }> {
  const res = await client.query<PlayerStateRow>(
    `SELECT account_id, wallet, avatar, inventory
       FROM portal.pokox_player_state
      WHERE account_id = $1`,
    [accountId],
  );
  if (res.rows.length > 0) return { row: res.rows[0], created: false };
  // Lazy-create with column defaults; the wallet default carries the same
  // starter grant the cookie era rendered for brand-new players.
  const inserted = await client.query<PlayerStateRow>(
    `INSERT INTO portal.pokox_player_state (account_id)
     VALUES ($1)
     ON CONFLICT (account_id) DO NOTHING
     RETURNING account_id, wallet, avatar, inventory`,
    [accountId],
  );
  if (inserted.rows.length > 0) return { row: inserted.rows[0], created: true };
  const raced = await client.query<PlayerStateRow>(
    `SELECT account_id, wallet, avatar, inventory
       FROM portal.pokox_player_state
      WHERE account_id = $1`,
    [accountId],
  );
  if (raced.rows.length > 0) return { row: raced.rows[0], created: false };
  throw new Error('player state resolution failed');
}

/**
 * The wallet is a view: balance is SUM(delta) over the player's ledger rows,
 * the transaction list is the newest ledger rows. First sight of an account
 * provisions its ledger position — a legacy JSONB wallet posts its one-time
 * balanced mint (never called for value again), a brand-new player gets the
 * starter grant through the ledger instead of a JSONB default.
 */
export async function readWallet(username: string): Promise<WalletState> {
  await ensureSchema();
  await ensureEconomySchema();
  const account = await getOrCreateAccount(username);
  return withFreshRead(async (client) => {
    await provisionPlayerLedgerAccount(client, account.userId);
    return deriveWalletView(client, account.userId);
  });
}

/** First-ledger-sight provisioning (idempotent; see wallet-migration.ts for
 * the batch sweep). Called inside the caller's transaction. */
async function provisionPlayerLedgerAccount(client: Queryable, userId: string): Promise<void> {
  const player = playerAccountName(userId);
  if (await hasAnyLedgerRows(client, player)) return;
  const { row, created } = await ensurePlayerState(client, userId);
  if (created) {
    // Brand-new player: the starter grant posts through the ledger (the
    // column default's starter JSONB on the new row is never its source).
    await postLedgerTransaction(client, buildStarterGrant(userId));
    return;
  }
  const legacy = validLegacyBalance(row.wallet);
  if (legacy !== null) {
    // Pre-cutover wallet: one balanced mint of exactly what the JSONB held
    // (including 0 — spent, nothing to preserve). Never trusted again after.
    if (legacy > 0) {
      await postLedgerTransaction(client, buildLegacyMint(userId, legacy));
    }
    return;
  }
  // Pre-existing row with a null or malformed wallet — the pre-cutover reader
  // rendered the starter default for those; grant it through the ledger.
  await postLedgerTransaction(client, buildStarterGrant(userId));
}

async function deriveWalletView(client: Queryable, userId: string): Promise<WalletState> {
  const player = playerAccountName(userId);
  const balance = await ledgerBalance(client, player);
  const transactions = await ledgerTransactions(client, player, MAX_WALLET_TXNS);
  return { balance, transactions };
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

function normalizeEquippedIds(raw: Partial<InventoryState> | null): string[] {
  return Array.isArray(raw?.equippedIds) ? raw!.equippedIds! : [];
}

/**
 * ownedIds re-derive from ledger asset_buy rows (meta->>'item_id') — they are
 * entitlements, i.e. value, and the ledger is the source of truth. equippedIds
 * stay in pokox_player_state: presentation state, not value.
 */
export async function readInventory(username: string): Promise<InventoryState> {
  await ensureSchema();
  await ensureEconomySchema();
  const account = await getOrCreateAccount(username);
  return withFreshRead(async (client) => {
    const row = await readPlayerState(client, account.userId);
    const ownedIds = await ownedItemIds(client, playerAccountName(account.userId));
    return { ownedIds, equippedIds: normalizeEquippedIds(row.inventory) };
  });
}

export async function writeInventory(username: string, inv: InventoryState): Promise<void> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  // Only the equipped list is written; ownedIds in the JSONB column are never
  // read or written anymore (they derive from the ledger).
  await getPool().query(
    `INSERT INTO portal.pokox_player_state (account_id, inventory, updated_at)
     VALUES ($1, $2, now())
     ON CONFLICT (account_id) DO UPDATE
        SET inventory = $2, updated_at = now()`,
    [account.userId, JSON.stringify({ ownedIds: [], equippedIds: inv.equippedIds })],
  );
}

export type PurchaseRefusal =
  | 'unknown_item'
  | 'not_cosmetic'
  | 'grants_power'
  | 'bad_price'
  | 'already_owned'
  | 'missing_developer'
  | 'insufficient';

export interface PurchaseOutcome {
  ok: boolean;
  error?: PurchaseRefusal;
}

/**
 * The purchase posts a whole balanced asset_buy transaction — player −price,
 * developer +85%, void +15% (ECO-04) — under the order id's idempotency key,
 * inside one SERIALIZABLE transaction with the balance check and the equip
 * merge. Item id, price and creator validate against the seeded catalogue
 * table, never against the caller. Refusals mirror buy_cosmetic (GAME-08/C1)
 * exactly, in order, before any Pokoins move.
 */
export async function purchaseItem(
  username: string,
  itemId: string,
  autoEquip: boolean,
  orderId?: string,
): Promise<PurchaseOutcome> {
  await ensureSchema();
  await ensureEconomySchema();
  const account = await getOrCreateAccount(username);
  const order = orderId && orderId.length > 0 ? orderId : crypto.randomUUID();
  const player = playerAccountName(account.userId);
  return withSerializableWrite(async (client) => {
    const item = await catalogueItem(client, itemId);
    if (!item) return { ok: false, error: 'unknown_item' };
    // ECO-02 retry semantics: an order id that already paid returns the
    // original outcome (ok) — before the refusal ladder, which is about new
    // orders. No rows are written either way.
    if (await orderAlreadyPaid(client, order)) {
      return { ok: true };
    }
    if (item.kind !== 'cosmetic') return { ok: false, error: 'not_cosmetic' };
    if (item.powerBonus !== 0) return { ok: false, error: 'grants_power' };
    if (item.price <= 0) return { ok: false, error: 'bad_price' };
    if (await ownsItem(client, player, itemId)) return { ok: false, error: 'already_owned' };
    if (item.creator.length === 0) return { ok: false, error: 'missing_developer' };

    // Cutover provision before the balance read: a legacy wallet posts its
    // one-time balanced mint; a brand-new player gets the starter grant.
    await provisionPlayerLedgerAccount(client, account.userId);

    const balance = await ledgerBalance(client, player);
    if (balance < item.price) return { ok: false, error: 'insufficient' };

    const posted = await postLedgerTransaction(
      client,
      buildAssetBuy({
        playerAccount: player,
        developerAccount: developerAccountName(item.creator),
        price: item.price,
        orderId: order,
        itemId,
        itemName: item.name,
      }),
    );
    if (posted === 'duplicate') {
      // The order already paid (client retry after a lost response): the
      // original outcome was success — return it instead of debiting twice.
      return { ok: true };
    }
    if (autoEquip) await addEquippedId(client, account.userId, itemId);
    return { ok: true };
  });
}

/** True when the order id already paid: any ledger row carrying its
 * asset_buy idem key (the debit row's guard proves the post happened). */
async function orderAlreadyPaid(client: Queryable, order: string): Promise<boolean> {
  const res = await client.query(
    `SELECT 1 FROM ledger_entries WHERE idem_key = $1 LIMIT 1`,
    [`asset_buy:${order}`],
  );
  return res.rows.length > 0;
}

async function addEquippedId(client: Queryable, accountId: string, itemId: string): Promise<void> {
  const row = await readPlayerState(client, accountId);
  const equipped = normalizeEquippedIds(row.inventory);
  if (equipped.includes(itemId)) return;
  await client.query(
    `UPDATE portal.pokox_player_state
        SET inventory = $2, updated_at = now()
      WHERE account_id = $1`,
    [accountId, JSON.stringify({ ownedIds: [], equippedIds: [...equipped, itemId] })],
  );
}

// ---------------------------------------------------------------------------
// Friends
// ---------------------------------------------------------------------------

export type AddFriendResult =
  | 'pending'
  | 'accepted'
  | 'exists'
  | 'self'
  | 'not_found'
  | 'limit';

function parseAvatarFromDb(raw: Partial<AvatarColors> | null | undefined): AvatarColors {
  return sanitizeAvatarColors(raw ?? undefined);
}

export async function listFriends(username: string): Promise<FriendEntry[]> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  // Fresh read: an accepted friend edge must be visible immediately.
  // Accepted edges are mutual regardless of which user sent the original request.
  const res = await withFreshRead((client) =>
    client.query<{
      friend_username: string | null;
      state: string;
      avatar: Partial<AvatarColors> | null;
    }>(
      `SELECT a.username AS friend_username, f.state, ps.avatar
       FROM pokox_friends f
       JOIN pokox_accounts a
         ON a.user_id = CASE WHEN f.user_id = $1 THEN f.friend_id ELSE f.user_id END
       LEFT JOIN portal.pokox_player_state ps
         ON ps.account_id = a.user_id
       WHERE (f.user_id = $1 OR f.friend_id = $1)
         AND f.state = 'accepted'
       ORDER BY f.created_at, a.username`,
      [account.userId],
    ),
  );
  const seen = new Set<string>();
  const friends: FriendEntry[] = [];
  for (const row of res.rows) {
    if (!row.friend_username) continue;
    const key = row.friend_username.toLowerCase();
    if (seen.has(key)) continue;
    seen.add(key);
    friends.push({
      username: row.friend_username,
      status: row.state === 'accepted' ? 'online' : 'offline',
      avatarColors: parseAvatarFromDb(row.avatar),
    });
  }
  return friends;
}

export async function listFriendRequests(username: string): Promise<{
  incoming: FriendRequestEntry[];
  outgoing: FriendRequestEntry[];
}> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  return withFreshRead(async (client) => {
    const incomingRes = await client.query<{
      username: string;
      created_at: Date | string;
      avatar: Partial<AvatarColors> | null;
    }>(
      `SELECT a.username, f.created_at, ps.avatar
       FROM pokox_friends f
       JOIN pokox_accounts a ON a.user_id = f.user_id
       LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
       WHERE f.friend_id = $1 AND f.state = 'pending'
       ORDER BY f.created_at DESC`,
      [account.userId],
    );
    const outgoingRes = await client.query<{
      username: string;
      created_at: Date | string;
      avatar: Partial<AvatarColors> | null;
    }>(
      `SELECT a.username, f.created_at, ps.avatar
       FROM pokox_friends f
       JOIN pokox_accounts a ON a.user_id = f.friend_id
       LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
       WHERE f.user_id = $1 AND f.state = 'pending'
       ORDER BY f.created_at DESC`,
      [account.userId],
    );
    const toIso = (v: Date | string) => (v instanceof Date ? v.toISOString() : String(v));
    return {
      incoming: incomingRes.rows.map((r) => ({
        username: r.username,
        requestedAt: toIso(r.created_at),
        avatarColors: parseAvatarFromDb(r.avatar),
      })),
      outgoing: outgoingRes.rows.map((r) => ({
        username: r.username,
        requestedAt: toIso(r.created_at),
        avatarColors: parseAvatarFromDb(r.avatar),
      })),
    };
  });
}

export async function addFriend(username: string, target: string): Promise<AddFriendResult> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const pool = getPool();
  if (target.toLowerCase() === username.toLowerCase()) return 'self';

  // Require an existing account — never auto-provision typo usernames.
  const targetRow = await pool.query<{ user_id: string }>(
    `SELECT user_id FROM pokox_accounts
      WHERE lower(username) = lower($1)
      LIMIT 1`,
    [target],
  );
  if (targetRow.rows.length === 0) return 'not_found';
  const friendId = targetRow.rows[0].user_id;

  // Check for any existing edge in either direction.
  const existingRow = await pool.query<{ user_id: string; friend_id: string; state: string }>(
    `SELECT user_id, friend_id, state FROM pokox_friends
      WHERE (user_id = $1 AND friend_id = $2)
         OR (user_id = $2 AND friend_id = $1)
      LIMIT 1`,
    [account.userId, friendId],
  );
  if (existingRow.rows.length > 0) {
    const edge = existingRow.rows[0];
    if (edge.state === 'accepted') return 'exists';
    if (edge.user_id === account.userId) return 'exists';
    // The other player already sent a request to us: sending one back accepts it.
    await pool.query(
      `UPDATE pokox_friends
          SET state = 'accepted'
        WHERE user_id = $1 AND friend_id = $2`,
      [friendId, account.userId],
    );
    return 'accepted';
  }

  const capRow = await pool.query<{ count: string }>(
    `SELECT count(*)::text AS count
       FROM pokox_friends
      WHERE (user_id = $1 OR friend_id = $1)`,
    [account.userId],
  );
  if (Number(capRow.rows[0]?.count ?? '0') >= FRIEND_CAP) return 'limit';

  await pool.query(
    `INSERT INTO pokox_friends (user_id, friend_id, state, source)
     VALUES ($1, $2, 'pending', 'portal')
     ON CONFLICT (user_id, friend_id) DO NOTHING`,
    [account.userId, friendId],
  );
  return 'pending';
}

export async function acceptFriendRequest(username: string, fromUsername: string): Promise<boolean> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query(
    `UPDATE pokox_friends f
        SET state = 'accepted'
       FROM pokox_accounts a
      WHERE f.user_id = a.user_id
        AND f.friend_id = $1
        AND lower(a.username) = lower($2)
        AND f.state = 'pending'`,
    [account.userId, fromUsername],
  );
  return (res.rowCount ?? 0) > 0;
}

export async function declineFriendRequest(username: string, fromUsername: string): Promise<boolean> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query(
    `DELETE FROM pokox_friends f
      USING pokox_accounts a
      WHERE f.user_id = a.user_id
        AND f.friend_id = $1
        AND lower(a.username) = lower($2)
        AND f.state = 'pending'`,
    [account.userId, fromUsername],
  );
  return (res.rowCount ?? 0) > 0;
}

export async function cancelFriendRequest(username: string, toUsername: string): Promise<boolean> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query(
    `DELETE FROM pokox_friends f
      USING pokox_accounts a
      WHERE f.friend_id = a.user_id
        AND f.user_id = $1
        AND lower(a.username) = lower($2)
        AND f.state = 'pending'`,
    [account.userId, toUsername],
  );
  return (res.rowCount ?? 0) > 0;
}

export async function removeFriend(username: string, target: string): Promise<boolean> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query(
    `DELETE FROM pokox_friends f
      USING pokox_accounts a
      WHERE ((f.user_id = $1 AND f.friend_id = a.user_id)
          OR (f.friend_id = $1 AND f.user_id = a.user_id))
        AND lower(a.username) = lower($2)`,
    [account.userId, target],
  );
  return (res.rowCount ?? 0) > 0;
}

export async function searchPlayers(
  viewerUsername: string,
  query: string,
): Promise<PlayerSearchResult[]> {
  await ensureSchema();
  const account = await getOrCreateAccount(viewerUsername);
  const trimmed = query.trim();
  const pattern = trimmed.length > 0 ? `%${trimmed}%` : '%';
  return withFreshRead(async (client) => {
    const res = await client.query<{
      user_id: string;
      username: string;
      avatar: Partial<AvatarColors> | null;
      edge_user_id: string | null;
      edge_state: string | null;
    }>(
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
      [account.userId, pattern, trimmed],
    );
    return res.rows.map((r) => {
      let relationship: PlayerRelationship = 'none';
      if (r.user_id === account.userId) {
        relationship = 'self';
      } else if (r.edge_state === 'accepted') {
        relationship = 'friends';
      } else if (r.edge_state === 'pending') {
        relationship = r.edge_user_id === account.userId ? 'outgoing' : 'incoming';
      }
      return {
        username: r.username,
        relationship,
        avatarColors: parseAvatarFromDb(r.avatar),
      };
    });
  });
}
