// OD-8 D1 — Chat history API for a game lobby.
//
// GET /api/games/[word]/chat — newest-last, capped at 50 (public read: the
// lobby chat panel is public, matching the live relay).
//
// POST /api/games/[word]/chat — persists one message. Called by the sender's
// own browser when it observes the host's CHAT relay echo (the host's
// confirmation the message was accepted and fanned out). Authorship is
// attributed here from the portal session; the request body's uid is display
// metadata only. Unauthenticated sends are refused with 401 — the host still
// relays them live, but nothing is stored.
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import {
  ChatMessageValidationError,
  readChatHistory,
  writeChatMessage,
} from '@/lib/server/chat-store';

interface ChatRouteContext {
  params: Promise<{ word: string }>;
}

export async function GET(_request: Request, context: ChatRouteContext) {
  const { word } = await context.params;
  try {
    const messages = await readChatHistory(word);
    return NextResponse.json({ messages });
  } catch (error) {
    if (error instanceof ChatMessageValidationError) {
      return NextResponse.json({ error: 'Invalid game word' }, { status: 400 });
    }
    return NextResponse.json({ error: 'Chat history unavailable' }, { status: 502 });
  }
}

export async function POST(request: Request, context: ChatRouteContext) {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Sign in to chat' }, { status: 401 });
  }
  const { word } = await context.params;
  let payload: unknown;
  try {
    payload = await request.json();
  } catch {
    return NextResponse.json({ error: 'Malformed request body' }, { status: 400 });
  }
  const body = payload as { uid?: unknown; text?: unknown };
  if (typeof body.uid !== 'string' || typeof body.text !== 'string') {
    return NextResponse.json({ error: 'Malformed request body' }, { status: 400 });
  }
  try {
    await writeChatMessage(word, body.uid, session.username, body.text);
    return NextResponse.json({ persisted: true });
  } catch (error) {
    if (error instanceof ChatMessageValidationError) {
      return NextResponse.json({ error: error.message }, { status: 400 });
    }
    return NextResponse.json({ error: 'Chat history unavailable' }, { status: 502 });
  }
}
