import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { evaluateUserBadges } from '@/lib/badges';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  type FriendEntry,
  type FriendRequestEntry,
  type PlayerSearchResult,
} from '@/lib/social/friend-entry';
import {
  acceptFriendRequest,
  addFriend,
  cancelFriendRequest,
  declineFriendRequest,
  listFriendRequests,
  listFriends,
  removeFriend,
  searchPlayers,
} from '@/lib/server/store';
import { recordNotification } from '@/lib/server/notification-store';

export type { FriendEntry, FriendRequestEntry, PlayerSearchResult };

const MAX_BODY_BYTES = 512;

interface UpstreamSocialPayload {
  friends?: FriendEntry[];
  incomingRequests?: FriendRequestEntry[];
  outgoingRequests?: FriendRequestEntry[];
  results?: PlayerSearchResult[];
  status?: string;
  error?: string;
}

function attachBadges<T extends { username: string }>(
  rows: T[],
): Array<T & { badges: ReturnType<typeof evaluateUserBadges>['primaryBadges'] }> {
  return rows.map((row) => ({
    ...row,
    badges: evaluateUserBadges({
      username: row.username,
      isInCreatorsGroup: false,
      totalGameVisits: 0,
    }).primaryBadges,
  }));
}

async function buildFallbackPayload(username: string) {
  const [friends, requests] = await Promise.all([
    listFriends(username),
    listFriendRequests(username),
  ]);
  return {
    authenticated: true,
    friends: attachBadges(friends),
    incomingRequests: attachBadges(requests.incoming),
    outgoingRequests: attachBadges(requests.outgoing),
  };
}

export async function GET(req?: Request) {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, friends: [], incomingRequests: [], outgoingRequests: [], results: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const query = req ? new URL(req.url).searchParams.get('q') : null;

  // Primary shared backend: control plane /v1/player/social
  const upstreamPath =
    query !== null
      ? `/v1/player/social?user=${encodeURIComponent(session.username)}&q=${encodeURIComponent(query)}`
      : `/v1/player/social?user=${encodeURIComponent(session.username)}`;
  const upstream = await forwardToControlPlane<UpstreamSocialPayload>(upstreamPath);
  if (upstream.ok && Array.isArray(upstream.data?.friends)) {
    return NextResponse.json(
      {
        authenticated: true,
        friends: upstream.data.friends,
        incomingRequests: upstream.data.incomingRequests ?? [],
        outgoingRequests: upstream.data.outgoingRequests ?? [],
        ...(query !== null ? { results: upstream.data.results ?? [] } : {}),
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  // Fallback to local BFF PG store if control plane is unavailable / not yet restarted
  const payload = await buildFallbackPayload(session.username);
  if (query !== null) {
    const results = await searchPlayers(session.username, query);
    return NextResponse.json(
      { ...payload, results: attachBadges(results) },
      { headers: privateNoStoreHeaders() },
    );
  }
  return NextResponse.json(payload, { headers: privateNoStoreHeaders() });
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

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large' }, { status: 413 });
  }

  let body: { action?: unknown; username?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const target = typeof body.username === 'string' ? body.username.trim() : '';
  if (target.length < 3 || target.length > 32) {
    return NextResponse.json({ error: 'Username must be 3–32 characters.' }, { status: 400 });
  }

  const action = typeof body.action === 'string' ? body.action : '';

  // Primary shared backend: control plane /v1/player/social
  const upstream = await forwardToControlPlane<UpstreamSocialPayload>(
    `/v1/player/social?user=${encodeURIComponent(session.username)}`,
    { method: 'POST', body: { action, username: target } },
  );
  if (upstream.ok && Array.isArray(upstream.data?.friends)) {
    const status = upstream.data.status;
    if (
      (action === 'add' || action === 'request' || action === 'accept') &&
      (status === 'pending' || status === 'accepted')
    ) {
      try {
        await recordNotification({
          recipientUsername: target,
          type: 'friend',
          payload: { actor: session.username },
        });
      } catch (error) {
        console.error('friend notification write failed:', error);
      }
    }
    return NextResponse.json(
      {
        authenticated: true,
        friends: upstream.data.friends,
        incomingRequests: upstream.data.incomingRequests ?? [],
        outgoingRequests: upstream.data.outgoingRequests ?? [],
        status,
      },
      { headers: privateNoStoreHeaders() },
    );
  }
  // Forward explicit 4xx validation responses from the control plane
  if (
    !upstream.ok &&
    (upstream.status === 400 ||
      upstream.status === 404 ||
      upstream.status === 409)
  ) {
    return NextResponse.json(
      { error: upstream.error ?? 'Request failed.' },
      { status: upstream.status, headers: privateNoStoreHeaders() },
    );
  }

  // Fallback to local BFF PG store if control plane is unavailable / not yet restarted
  let status: string | undefined;
  if (action === 'add' || action === 'request') {
    const result = await addFriend(session.username, target);
    status = result;
    if (result === 'self') {
      return NextResponse.json({ error: 'Cannot add yourself.' }, { status: 400 });
    }
    if (result === 'not_found') {
      return NextResponse.json(
        { error: `No player found with username "${target}".` },
        { status: 404 },
      );
    }
    if (result === 'limit') {
      return NextResponse.json(
        { error: 'Friend limit reached (50 max).' },
        { status: 409 },
      );
    }
    if (result === 'pending' || result === 'accepted') {
      try {
        await recordNotification({
          recipientUsername: target,
          type: 'friend',
          payload: { actor: session.username },
        });
      } catch (error) {
        console.error('friend notification write failed:', error);
      }
    }
  } else if (action === 'accept') {
    const ok = await acceptFriendRequest(session.username, target);
    status = ok ? 'accepted' : 'not_found';
    if (ok) {
      try {
        await recordNotification({
          recipientUsername: target,
          type: 'friend',
          payload: { actor: session.username },
        });
      } catch (error) {
        console.error('friend notification write failed:', error);
      }
    }
  } else if (action === 'decline') {
    const ok = await declineFriendRequest(session.username, target);
    status = ok ? 'declined' : 'not_found';
  } else if (action === 'cancel') {
    const ok = await cancelFriendRequest(session.username, target);
    status = ok ? 'cancelled' : 'not_found';
  } else if (action === 'remove') {
    await removeFriend(session.username, target);
    status = 'removed';
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const payload = await buildFallbackPayload(session.username);
  return NextResponse.json({ ...payload, status }, { headers: privateNoStoreHeaders() });
}
