import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { setGameFeedback } from '@/lib/server/feedback-store';
import { ensureAccount } from '@/lib/server/store';

interface GameWordRouteContext {
  params: Promise<{ word: string }>;
}

/**
 * OD-1 D1 like-% vote BFF: one ±1 vote per account per game, relayed to the
 * feedback store with the session-resolved account id. The store's
 * flip-on-double-vote rule means a repeated same-value vote toggles off; the
 * route just relays the resulting aggregate.
 */
export async function POST(req: Request, { params }: GameWordRouteContext) {
  const { word } = await params;
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  // Economy tier: a portal write, one row touched per accepted vote.
  const limited = enforceRateLimit(req, 'economy', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let value: unknown;
  try {
    const body = (await req.json()) as { value?: unknown };
    value = body.value;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }
  if (typeof value !== 'number' || !Number.isInteger(value) || (value !== 1 && value !== -1)) {
    return NextResponse.json({ error: 'value must be 1 or -1.' }, { status: 400 });
  }

  try {
    const account = await ensureAccount(session.username);
    const state = await setGameFeedback(word, account.userId, value);
    return NextResponse.json({ voted: state.voted, likePct: state.likePct });
  } catch (error) {
    console.error('[feedback] vote failed:', error);
    return NextResponse.json({ error: 'Feedback store unavailable.' }, { status: 502 });
  }
}
