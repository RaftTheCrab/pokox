// OD-8 D2 — Account linkage for verified Firebase identities.
//
// On a verified sign-in the canonical account row is resolved by Firebase UID
// first (returning users), then by username claim (an existing portal row
// with the `portal:<username>` placeholder keeps its wallet, avatar,
// inventory, and friends and is upgraded in place), else created fresh.
// The upgrade is idempotent: a returning user's second sign-in finds the row
// by UID and touches nothing. All statements parameterized (store rule).
import type { AccountRow } from './store';
import { ensureSchema, withFreshRead } from './pg';

export class AccountConflictError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'AccountConflictError';
  }
}

function toAccountRow(row: {
  user_id: string;
  firebase_uid: string;
  username: string | null;
}): AccountRow {
  return { userId: row.user_id, firebaseUid: row.firebase_uid, username: row.username };
}

/** Checks if a canonical account already exists for a verified Firebase UID. */
export async function findAccountByUid(firebaseUid: string): Promise<AccountRow | null> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const res = await client.query(
      `SELECT user_id, firebase_uid, username
         FROM pokox_accounts
        WHERE firebase_uid = $1
        LIMIT 1`,
      [firebaseUid],
    );
    return res.rows.length > 0 ? toAccountRow(res.rows[0]) : null;
  });
}

/**
 * Resolves the canonical account for a verified Firebase identity. The
 * display username is the verified email's local part — it is unique per
 * Firebase user, and the portal never trusts a client-supplied handle.
 * Claims the existing `portal:<username>` placeholder row when one exists so
 * pre-Firebase player state carries over, then upgrades its firebase_uid.
 */
export async function resolveVerifiedAccount(
  firebaseUid: string,
  username: string,
): Promise<AccountRow> {
  await ensureSchema();
  // Whole resolution inside one explicit transaction: Hyperdrive's query
  // cache serves pooled statements from a snapshot keyed on query text (see
  // withFreshRead in pg.ts) — stale reads here would fork canonical accounts.
  return withFreshRead(async (client) => {
    // 1. Returning user: the UID already links a canonical row.
    const byUid = await client.query(
      `SELECT user_id, firebase_uid, username
        FROM pokox_accounts
       WHERE firebase_uid = $1
       LIMIT 1`,
      [firebaseUid],
    );
    if (byUid.rows.length > 0) return toAccountRow(byUid.rows[0]);

    // 2. Pre-Firebase portal row: claim it by username and upgrade the
    // placeholder in place (keeps wallet/avatar/inventory/friends).
    const claimed = await client.query(
      `UPDATE pokox_accounts
          SET firebase_uid = $1
        WHERE lower(username) = lower($2)
          AND firebase_uid = $3
        RETURNING user_id, firebase_uid, username`,
      [firebaseUid, username, `portal:${username}`],
    );
    if (claimed.rows.length > 0) return toAccountRow(claimed.rows[0]);

    // 3. A row exists under this username with a different uid: refuse to
    // adopt another identity's account (prevents handle-collision takeover).
    const adopt = await client.query(
      `SELECT user_id, firebase_uid, username
         FROM pokox_accounts
        WHERE lower(username) = lower($1)
        LIMIT 1`,
      [username],
    );
    if (adopt.rows.length > 0) {
      throw new AccountConflictError('Username is already linked to another account.');
    }

    // 4. Brand-new identity: create the canonical row linked to the UID.
    const inserted = await client.query(
      `INSERT INTO pokox_accounts (user_id, firebase_uid, username)
       VALUES ($1, $2, $3)
       ON CONFLICT DO NOTHING
       RETURNING user_id, firebase_uid, username`,
      [`u-${crypto.randomUUID()}`, firebaseUid, username],
    );
    if (inserted.rows.length > 0) return toAccountRow(inserted.rows[0]);

    // Lost a create race: re-read by UID, then check username conflict.
    const raced = await client.query(
      `SELECT user_id, firebase_uid, username
         FROM pokox_accounts
        WHERE firebase_uid = $1 OR lower(username) = lower($2)
        LIMIT 1`,
      [firebaseUid, username],
    );
    if (raced.rows.length > 0) {
      if (raced.rows[0].firebase_uid !== firebaseUid) {
        throw new AccountConflictError('Username is already linked to another account.');
      }
      return toAccountRow(raced.rows[0]);
    }
    throw new Error('account resolution failed');
  });
}
