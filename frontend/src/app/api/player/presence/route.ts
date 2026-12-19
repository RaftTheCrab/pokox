import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { unsealSignedJson } from '@/lib/auth/signed-cookie';
import { controlPlaneBaseUrl, serviceTokenHeaders } from '@/lib/games/ticket';
import {
  mapFriendPresence,
  SOCIAL_COOKIE_NAME,
  type FriendEntry,
  type WorkerPresenceRow,
} from '@/lib/social/friend-entry';

async function readFriends(): Promise<FriendEntry[]> {
  const store = await cookies();
  const raw = store.get(SOCIAL_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<FriendEntry[]>(raw);
  return Array.isArray(parsed) ? parsed : [];
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, friends: [] });
  }

  const friends = await readFriends();

  // One batched worker query for the whole list, in request order.
  const baseUrl = controlPlaneBaseUrl();
  if (!baseUrl || friends.length === 0) {
    return NextResponse.json({
      authenticated: true,
      friends: friends.map((f) => mapFriendPresence(f, [])),
    });
  }

  const users = friends.map((f) => f.username).join(',');
  const res = await fetch(`${baseUrl}/v1/presence?users=${encodeURIComponent(users)}`, {
    headers: serviceTokenHeaders(),
    cache: 'no-store',
  });
  if (!res.ok) {
    return NextResponse.json({ error: 'Presence service is unavailable.' }, { status: 502 });
  }
  const rows = (await res.json()) as WorkerPresenceRow[];

  return NextResponse.json({
    authenticated: true,
    friends: friends.map((f) => mapFriendPresence(f, rows)),
  });
}
