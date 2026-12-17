import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { type FriendEntry } from '@/lib/social/friend-entry';
import { addFriend, listFriends, removeFriend } from '@/lib/server/store';

// Existing import surface: the social page imports FriendEntry from this route.
// Kept as a re-export while callers migrate to the shared module.
export type { FriendEntry };

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, friends: [] });
  }
  // The store applies the DEFAULT_FRIENDS fixture for brand-new accounts and
  // resolves edges to the FriendEntry vocabulary; host-written edges
  // (source='host') appear alongside portal-added ones.
  const friends = await listFriends(session.username);
  return NextResponse.json({ authenticated: true, friends });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { action?: unknown; username?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const target = typeof body.username === 'string' ? body.username.trim() : '';
  if (target.length < 3 || target.length > 32) {
    return NextResponse.json({ error: 'Username must be 3–32 characters.' }, { status: 400 });
  }

  if (body.action === 'add') {
    const result = await addFriend(session.username, target);
    if (result === 'self') {
      return NextResponse.json({ error: 'Cannot add yourself.' }, { status: 400 });
    }
    // 'exists' (already friends, or the 50 cap) is silent no-op, matching the
    // cookie behavior of leaving the list unchanged.
  } else if (body.action === 'remove') {
    await removeFriend(session.username, target);
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const friends = await listFriends(session.username);
  return NextResponse.json({ friends });
}
