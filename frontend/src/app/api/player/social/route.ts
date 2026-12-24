import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { type FriendEntry } from '@/lib/social/friend-entry';
import { addFriend, listFriends, removeFriend } from '@/lib/server/store';

export type { FriendEntry };

const MAX_BODY_BYTES = 512;

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, friends: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const friends = await listFriends(session.username);
  return NextResponse.json(
    { authenticated: true, friends },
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

  if (body.action === 'add') {
    const result = await addFriend(session.username, target);
    if (result === 'self') {
      return NextResponse.json({ error: 'Cannot add yourself.' }, { status: 400 });
    }
  } else if (body.action === 'remove') {
    await removeFriend(session.username, target);
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const friends = await listFriends(session.username);
  return NextResponse.json({ friends }, { headers: privateNoStoreHeaders() });
}
