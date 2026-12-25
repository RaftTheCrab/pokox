import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { evaluateUserBadges } from '@/lib/badges';
import { sanitizeAvatarColors, type AvatarColors } from '@/lib/player/avatar';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { ensureSchema, getPool, withFreshRead } from '@/lib/server/pg';
import type { UserBadge } from '@/components/ui/BadgeIcon';

export interface FollowUserEntry {
  username: string;
  avatarColors: AvatarColors;
  badges: UserBadge[];
  followedAt: string;
}

interface FollowRow {
  username: string;
  created_at: Date | string;
  avatar: Partial<AvatarColors> | null;
}

function mapFollowRows(rows: FollowRow[]): FollowUserEntry[] {
  return rows.map((r) => ({
    username: r.username,
    avatarColors: sanitizeAvatarColors(r.avatar ?? undefined),
    badges: evaluateUserBadges({
      username: r.username,
      isInCreatorsGroup: false,
      totalGameVisits: 0,
    }).primaryBadges,
    followedAt: r.created_at instanceof Date ? r.created_at.toISOString() : String(r.created_at),
  }));
}

async function listFollowData(username: string) {
  await ensureSchema();
  const key = username.trim().toLowerCase();
  return withFreshRead(async (client) => {
    const [followingRes, followersRes] = await Promise.all([
      client.query<FollowRow>(
        `SELECT f.followee_username AS username, f.created_at, ps.avatar
           FROM portal.player_follows f
           LEFT JOIN pokox_accounts a ON lower(a.username) = lower(f.followee_username)
           LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
          WHERE lower(f.follower_username) = $1
          ORDER BY f.created_at DESC
          LIMIT 100`,
        [key],
      ),
      client.query<FollowRow>(
        `SELECT f.follower_username AS username, f.created_at, ps.avatar
           FROM portal.player_follows f
           LEFT JOIN pokox_accounts a ON lower(a.username) = lower(f.follower_username)
           LEFT JOIN portal.pokox_player_state ps ON ps.account_id = a.user_id
          WHERE lower(f.followee_username) = $1
          ORDER BY f.created_at DESC
          LIMIT 100`,
        [key],
      ),
    ]);
    return {
      following: mapFollowRows(followingRes.rows),
      followers: mapFollowRows(followersRes.rows),
    };
  });
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, following: [], followers: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const data = await listFollowData(session.username);
  return NextResponse.json(
    { authenticated: true, ...data },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'default', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { action?: unknown; username?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const target = typeof body.username === 'string' ? body.username.trim() : '';
  if (target.length < 3 || target.length > 32) {
    return NextResponse.json({ error: 'Invalid username.' }, { status: 400 });
  }
  if (target.toLowerCase() === session.username.toLowerCase()) {
    return NextResponse.json({ error: 'Cannot follow yourself.' }, { status: 400 });
  }

  await ensureSchema();
  const pool = getPool();
  const targetRes = await pool.query<{ username: string }>(
    `SELECT username FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1`,
    [target],
  );
  if (targetRes.rows.length === 0) {
    return NextResponse.json({ error: 'User not found.' }, { status: 404 });
  }
  const canonicalTarget = targetRes.rows[0].username;

  if (body.action === 'follow') {
    await pool.query(
      `INSERT INTO portal.player_follows (follower_username, followee_username)
       VALUES ($1, $2)
       ON CONFLICT (follower_username, followee_username) DO NOTHING`,
      [session.username, canonicalTarget],
    );
  } else if (body.action === 'unfollow') {
    await pool.query(
      `DELETE FROM portal.player_follows
        WHERE lower(follower_username) = lower($1)
          AND lower(followee_username) = lower($2)`,
      [session.username, canonicalTarget],
    );
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const [data, countRes] = await Promise.all([
    listFollowData(session.username),
    pool.query<{ count: string }>(
      `SELECT count(*)::text AS count
         FROM portal.player_follows
        WHERE lower(followee_username) = lower($1)`,
      [canonicalTarget],
    ),
  ]);

  return NextResponse.json(
    {
      ok: true,
      isFollowing: body.action === 'follow',
      targetFollowersCount: Number(countRes.rows[0]?.count ?? 0),
      ...data,
    },
    { headers: privateNoStoreHeaders() },
  );
}
