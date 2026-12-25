import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { controlPlaneBaseUrl, webControlPlaneHeaders } from '@/lib/games/ticket';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { listFriends } from '@/lib/server/store';
import {
  mapFriendPresence,
  type WorkerPresenceRow,
} from '@/lib/social/friend-entry';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, friends: [] },
      { headers: privateNoStoreHeaders() },
    );
  }

  const friends = await listFriends(session.username);
  const baseUrl = controlPlaneBaseUrl();
  if (!baseUrl || friends.length === 0) {
    return NextResponse.json(
      {
        authenticated: true,
        friends: friends.map((f) => mapFriendPresence(f, [])),
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 2500);
  try {
    const users = friends.map((f) => f.username).join(',');
    const res = await fetch(`${baseUrl}/v1/presence?users=${encodeURIComponent(users)}`, {
      headers: webControlPlaneHeaders(),
      signal: controller.signal,
      cache: 'no-store',
    });
    if (!res.ok) {
      return NextResponse.json(
        { error: 'Presence service is unavailable.' },
        { status: 502, headers: privateNoStoreHeaders() },
      );
    }
    const rows = (await res.json()) as WorkerPresenceRow[];
    return NextResponse.json(
      {
        authenticated: true,
        friends: friends.map((f) => mapFriendPresence(f, rows)),
      },
      { headers: privateNoStoreHeaders() },
    );
  } catch {
    return NextResponse.json(
      { error: 'Presence service timed out.' },
      { status: 502, headers: privateNoStoreHeaders() },
    );
  } finally {
    clearTimeout(timeout);
  }
}
