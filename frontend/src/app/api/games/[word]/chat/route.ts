import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, hitRateLimit, rateLimitedResponse } from '@/lib/security/rate-limit';
import { ChatMessageValidationError, readChatHistory, writeChatMessage } from '@/lib/server/chat-store';
import { recordModerationEvent } from '@/lib/server/moderation-store';

interface GameWordRouteContext {
  params: Promise<{ word: string }>;
}

/**
 * OD-1 D2 lobby-chat BFF for the game-detail page (GET history, POST send).
 * History is a signed-in read under the generous default tier; sends are
 * session-attributed (the client-supplied uid is never trusted) under the
 * chat tier, with an emit-once flood event to the moderation sink.
 */
export async function GET(req: Request, { params }: GameWordRouteContext) {
  const { word } = await params;
  const session = await getServerSession();
  // Default tier (public reads): per user, IP fallback for signed-out callers.
  const decision = hitRateLimit('default', session?.username ?? clientIpFrom(req));
  if (!decision.allowed) return rateLimitedResponse(decision.retryAfterSec);
  if (!session) {
    return NextResponse.json({ error: 'Sign in to chat' }, { status: 401 });
  }
  try {
    const messages = await readChatHistory(word);
    return NextResponse.json({ messages });
  } catch (error) {
    console.error('[chat] history read failed:', error);
    return NextResponse.json({ error: 'Chat history is unavailable.' }, { status: 502 });
  }
}

export async function POST(req: Request, { params }: GameWordRouteContext) {
  const { word } = await params;
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  // Chat tier (plan 27 §2.2): per user, IP fallback for signed-out callers.
  const decision = hitRateLimit('chat', session?.username ?? clientIpFrom(req));
  if (!decision.allowed) {
    // Emit-once flood event, non-fatal: the abuse block still returns 429.
    if (decision.justTripped) {
      try {
        await recordModerationEvent({
          source: 'portal_chat_flood',
          gameWord: word,
          suspectUids: [],
          suspectUsernames: session ? [session.username] : [],
          evidenceRowId: null,
          category: 'spam',
        });
      } catch (error) {
        console.error('[chat] flood moderation event failed:', error);
      }
    }
    return rateLimitedResponse(decision.retryAfterSec);
  }
  if (!session) {
    return NextResponse.json({ error: 'Sign in to chat' }, { status: 401 });
  }

  let text = '';
  try {
    const body = (await req.json()) as { text?: unknown };
    text = typeof body.text === 'string' ? body.text : '';
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  try {
    // Authorship is session-attributed: the portal session only knows the
    // username, so it is both the uid and the display name. The client body's
    // uid field is ignored (it is a claim, not a fact).
    await writeChatMessage(word, session.username, session.username, text);
    return NextResponse.json({ persisted: true });
  } catch (error) {
    if (error instanceof ChatMessageValidationError) {
      return NextResponse.json({ error: error.message }, { status: 400 });
    }
    console.error('[chat] write failed:', error);
    return NextResponse.json({ error: 'Chat store is unavailable.' }, { status: 502 });
  }
}
