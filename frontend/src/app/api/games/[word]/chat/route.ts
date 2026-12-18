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
// OD-1 D2: the route now opens with the same CSRF guard every other mutating
// route has, rate-limits the chat tier per docs/plan/27 §2.2, and emits an
// append-only moderation event when a sender trips the threshold (spec D3).
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import {
  clientIpFrom,
  enforceRateLimit,
  hitRateLimit,
  rateLimitedResponse,
} from '@/lib/security/rate-limit';
import { recordModerationEvent } from '@/lib/server/moderation-store';
import {
  ChatMessageValidationError,
  readChatHistory,
  writeChatMessage,
} from '@/lib/server/chat-store';

interface ChatRouteContext {
  params: Promise<{ word: string }>;
}

// Detector identity for the moderation events (spec D3). `spam` follows the
// moderation_gate.py vocabulary convention (lowercase; reason_code =
// MOD_<CATEGORY>); the gate's "e.g." list treats categories as extensible.
const CHAT_FLOOD_SOURCE = 'portal_chat_flood';
const CHAT_FLOOD_CATEGORY = 'spam';

export async function GET(request: Request, context: ChatRouteContext) {
  // The unauthenticated Postgres-hot read gets the generous default tier.
  const limited = enforceRateLimit(request, 'default', clientIpFrom(request));
  if (limited) return limited;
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
  if (!isSameOriginRequest(request)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const { word } = await context.params;
  const identity = session?.username ?? clientIpFrom(request);
  const decision = hitRateLimit('chat', identity);
  if (!decision.allowed) {
    if (decision.justTripped) {
      // Emit-once per window (justTripped): a flood must not amplify into one
      // audit row per blocked request. No chat row exists to cite — the
      // message was refused before storage; the session identity is the
      // suspect, and the body's display uid is never treated as verified.
      try {
        await recordModerationEvent({
          source: CHAT_FLOOD_SOURCE,
          gameWord: word.slice(0, 64),
          suspectUids: [],
          suspectUsernames: session ? [session.username] : [],
          evidenceRowId: null,
          category: CHAT_FLOOD_CATEGORY,
        });
      } catch (error) {
        // The audit sink must never fail the abuse block; surface for ops.
        console.error('moderation event write failed:', error);
      }
    }
    return rateLimitedResponse(decision.retryAfterSec);
  }
  if (!session) {
    return NextResponse.json({ error: 'Sign in to chat' }, { status: 401 });
  }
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
