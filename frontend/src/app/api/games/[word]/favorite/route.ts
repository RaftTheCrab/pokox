import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { ensureSchema, withFreshRead } from '@/lib/server/pg';

interface GameWordRouteContext {
  params: Promise<{ word: string }>;
}

/**
 * OD-1 D3 favorite event: a signed-in favorite of someone else's game emits
 * one notification row addressed to the creator's account, resolved and
 * inserted in a single transaction (the same shape recordNotification uses,
 * inlined so the route bypasses the per-recipient store indirection).
 * A creator with no account row gets no fabricated notification; favoriting
 * your own game is not a social event.
 */
export async function POST(req: Request, { params }: GameWordRouteContext) {
  const { word } = await params;
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'economy', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Sign in to favorite.' }, { status: 401 });
  }

  const games = await fetchCatalogGames();
  const game = games.find((candidate) => candidate.word.toLowerCase() === word.toLowerCase());
  if (!game) {
    return NextResponse.json({ error: 'Game not found in catalog.' }, { status: 404 });
  }

  if (game.creator.toLowerCase() === session.username.toLowerCase()) {
    return NextResponse.json({ delivered: false }, { status: 200 });
  }

  try {
    await ensureSchema();
    const delivered = await withFreshRead(async (client) => {
      // The recipient's canonical account row must exist; a missing row means
      // the creator is not a real account and the event has nowhere to land.
      const account = await client.query<{ user_id: string }>(
        'SELECT user_id FROM pokox_accounts WHERE lower(username) = lower($1) LIMIT 1',
        [game.creator],
      );
      if (account.rows.length === 0) return false;
      await client.query(
        'INSERT INTO portal.notifications (account_id, type, payload) VALUES ($1, $2, $3)',
        [account.rows[0].user_id, 'favorite', JSON.stringify({ actor: session.username, game: game.word, title: game.title })],
      );
      return true;
    });
    return NextResponse.json({ delivered }, { status: 201 });
  } catch (error) {
    console.error('[favorite] notification emission failed:', error);
    return NextResponse.json({ error: 'Notification store unavailable.' }, { status: 502 });
  }
}
