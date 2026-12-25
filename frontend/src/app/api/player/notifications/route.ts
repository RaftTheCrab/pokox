// OD-1 D3 — Notifications API. GET serves the signed-in player's events
// (newest-first) with the unread count for the bell badge; POST marks all
// unread events read. Emission is not a client concern: favorite and friend
// events are recorded server-side where the player action happens (the
// favorite route and the social route), never through this endpoint.
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import {
  countUnreadNotifications,
  listNotifications,
  markAllNotificationsRead,
} from '@/lib/server/notification-store';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, notifications: [], unread: 0 });
  }
  const [notifications, unread] = await Promise.all([
    listNotifications(session.username),
    countUnreadNotifications(session.username),
  ]);
  return NextResponse.json({ authenticated: true, notifications, unread });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }
  const markedRead = await markAllNotificationsRead(session.username);
  return NextResponse.json({ markedRead });
}
