import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { moderateText } from '@/lib/moderation/filter';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  appendDirectMessage,
  countUnreadForUser,
  listMessagesForUser,
  listThreadMessages,
  markThreadRead,
  type StoredDirectMessage,
} from '@/lib/server/messages-store';
import {
  isPgConfigured,
  pgAppendDirectMessage,
  pgCountUnreadForUser,
  pgListMessagesForUser,
  pgListThreadMessages,
  pgMarkThreadRead,
} from '@/lib/server/bff-pg-store';

export type DirectMessage = StoredDirectMessage;

const MAX_BODY_BYTES = 1024;
const USER_PATTERN = /^[a-z0-9_.-]{2,32}$/i;

export async function GET(req: Request) {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, messages: [], unreadCount: 0 },
      { headers: privateNoStoreHeaders() },
    );
  }

  const { searchParams } = new URL(req.url);
  const peer = (searchParams.get('with') ?? '').trim();
  const upstream = await forwardToControlPlane<{ messages: DirectMessage[]; unreadCount: number }>(
    `/v1/player/messages?user=${encodeURIComponent(session.username)}`,
  );
  if (upstream.ok && Array.isArray(upstream.data?.messages)) {
    const allMessages = upstream.data.messages;
    const filtered = peer && USER_PATTERN.test(peer)
      ? allMessages.filter(
          (m) =>
            (m.from.toLowerCase() === session.username.toLowerCase() && m.to.toLowerCase() === peer.toLowerCase()) ||
            (m.from.toLowerCase() === peer.toLowerCase() && m.to.toLowerCase() === session.username.toLowerCase()),
        )
      : allMessages;
    return NextResponse.json(
      {
        authenticated: true,
        username: session.username,
        messages: filtered,
        unreadCount: typeof upstream.data.unreadCount === 'number' ? upstream.data.unreadCount : 0,
      },
      { headers: privateNoStoreHeaders() },
    );
  }
  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'Messages store unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }
  const messages = peer && USER_PATTERN.test(peer)
    ? usePg
      ? await pgListThreadMessages(session.username, peer)
      : listThreadMessages(session.username, peer)
    : usePg
      ? await pgListMessagesForUser(session.username)
      : listMessagesForUser(session.username);
  const unreadCount = usePg
    ? await pgCountUnreadForUser(session.username)
    : countUnreadForUser(session.username);

  return NextResponse.json(
    {
      authenticated: true,
      username: session.username,
      messages,
      unreadCount,
    },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body.' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large.' }, { status: 413 });
  }

  let body: { to?: unknown; body?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const to = typeof body.to === 'string' ? body.to.trim() : '';
  const rawText = typeof body.body === 'string' ? body.body.trim() : '';

  if (!USER_PATTERN.test(to)) {
    return NextResponse.json({ error: 'Invalid recipient username.' }, { status: 400 });
  }
  if (to.toLowerCase() === session.username.toLowerCase()) {
    return NextResponse.json({ error: 'You cannot message yourself.' }, { status: 400 });
  }
  if (rawText.length < 1 || rawText.length > 400) {
    return NextResponse.json({ error: 'Message must be 1–400 characters.' }, { status: 400 });
  }

  const mod = moderateText(rawText);
  if (!mod.allowed) {
    return NextResponse.json(
      { error: 'Your message was blocked by moderation.' },
      { status: 400, headers: privateNoStoreHeaders() },
    );
  }
  const text = mod.sanitized;

  const upstream = await forwardToControlPlane<{ sent: boolean; message: DirectMessage; unreadCount: number }>(
    `/v1/player/messages?user=${encodeURIComponent(session.username)}`,
    { method: 'POST', body: { to, body: text } },
  );
  if (upstream.ok && upstream.data?.message) {
    const listUpstream = await forwardToControlPlane<{ messages: DirectMessage[]; unreadCount: number }>(
      `/v1/player/messages?user=${encodeURIComponent(session.username)}`,
    );
    return NextResponse.json(
      {
        sent: true,
        message: upstream.data.message,
        messages: listUpstream.ok && Array.isArray(listUpstream.data?.messages) ? listUpstream.data.messages : [upstream.data.message],
        unreadCount: typeof upstream.data.unreadCount === 'number' ? upstream.data.unreadCount : 0,
      },
      { status: 201, headers: privateNoStoreHeaders() },
    );
  }

  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'Messages store unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }
  const message = usePg
    ? await pgAppendDirectMessage(session.username, to, text)
    : appendDirectMessage(session.username, to, text);
  const messages = usePg
    ? await pgListMessagesForUser(session.username)
    : listMessagesForUser(session.username);
  const unreadCount = usePg
    ? await pgCountUnreadForUser(session.username)
    : countUnreadForUser(session.username);

  return NextResponse.json(
    {
      sent: true,
      message,
      messages,
      unreadCount,
    },
    { status: 201, headers: privateNoStoreHeaders() },
  );
}

export async function PATCH(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let body: { with?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const peer = typeof body.with === 'string' ? body.with.trim() : '';
  if (!USER_PATTERN.test(peer)) {
    return NextResponse.json({ error: 'Invalid username.' }, { status: 400 });
  }

  const upstream = await forwardToControlPlane<{ updated: number; unreadCount: number }>(
    `/v1/player/messages?user=${encodeURIComponent(session.username)}`,
    { method: 'PATCH', body: { with: peer } },
  );
  if (upstream.ok) {
    return NextResponse.json(
      {
        updated: typeof upstream.data?.updated === 'number' ? upstream.data.updated : 0,
        unreadCount: typeof upstream.data?.unreadCount === 'number' ? upstream.data.unreadCount : 0,
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'Messages store unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }
  const updated = usePg
    ? await pgMarkThreadRead(session.username, peer)
    : markThreadRead(session.username, peer);
  const unreadCount = usePg
    ? await pgCountUnreadForUser(session.username)
    : countUnreadForUser(session.username);
  return NextResponse.json(
    { updated, unreadCount },
    { headers: privateNoStoreHeaders() },
  );
}
