import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { isPgConfigured, pgListCommunities } from '@/lib/server/bff-pg-store';
import { CREATORS_GROUP_ID, evaluateUserBadges } from '@/lib/badges';

export async function GET(req: Request) {
  const session = await getServerSession();
  const { searchParams } = new URL(req.url);
  const requestedUser = (searchParams.get('username') ?? '').trim();
  const targetUser = requestedUser || session?.username || '';

  if (!targetUser) {
    return NextResponse.json(
      { authenticated: false, username: null, primaryBadges: [], achievements: [] },
      { headers: privateNoStoreHeaders() },
    );
  }

  let isInCreatorsGroup = false;
  if (isPgConfigured()) {
    try {
      const lookupKey =
        !requestedUser && session?.uid ? session.uid : targetUser;
      const communities = await pgListCommunities(lookupKey);
      isInCreatorsGroup = communities.some(
        (c) => c.id === CREATORS_GROUP_ID && c.joined,
      );
    } catch {
      // ignore store error and still resolve private allowlists
    }
  }

  // Visit counter hook: currently 0 until live visit telemetry is wired.
  const totalGameVisits = 0;

  const { primaryBadges, achievements } = evaluateUserBadges({
    username: targetUser,
    isInCreatorsGroup,
    totalGameVisits,
  });

  return NextResponse.json(
    {
      authenticated: Boolean(session),
      username: targetUser,
      totalGameVisits,
      primaryBadges,
      achievements,
    },
    { headers: privateNoStoreHeaders() },
  );
}
