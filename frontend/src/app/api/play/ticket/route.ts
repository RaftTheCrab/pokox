import { randomBytes } from 'node:crypto';
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import {
  buildMatchmakeBody,
  controlPlaneBaseUrl,
  isLaunchTicket,
  serviceTokenHeaders,
} from '@/lib/games/ticket';
import { launchHandleStore } from '@/lib/games/launch-handle-store';
import { isValidGameWord } from '@/lib/launcher/protocol';

// OD-3 D3: this route is the Join front door. A signed-in click sends the
// word; the portal resolves it against the registry catalog, matchmakes,
// mints a single-use opaque handle, and holds the launch ticket for the
// client's /v1/tickets/exchange to redeem. The browser only ever sees the
// handle — no ticket, no secret crosses the wire here.

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  // Match tier (plan 27 §2.2): per user, IP fallback for signed-out callers —
  // each accepted request fans out to two control-plane calls.
  const limited = enforceRateLimit(req, 'match', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  const baseUrl = controlPlaneBaseUrl();
  if (!baseUrl) {
    return NextResponse.json({ error: 'Launch service is not configured.' }, { status: 503 });
  }

  let word = '';
  try {
    const body = (await req.json()) as { word?: unknown };
    word = typeof body.word === 'string' ? body.word.trim() : '';
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }
  if (!isValidGameWord(word)) {
    return NextResponse.json({ error: 'word is required (3–24 characters).' }, { status: 400 });
  }

  // Resolve the clicked word to its registry row. The row's word_key is what
  // the matchmake endpoint signs the ticket against; it never involves
  // client-supplied keys. The catalog read is public, but the forward still
  // presents the service token (OD-2 D1).
  const catalogRes = await fetch(`${baseUrl}/v1/catalog`, {
    headers: serviceTokenHeaders(),
    cache: 'no-store',
  });
  if (!catalogRes.ok) {
    return NextResponse.json({ error: 'Catalog is unavailable.' }, { status: 502 });
  }
  const catalog = (await catalogRes.json()) as {
    games?: Array<{ game_id?: unknown; word_key?: unknown; live_word?: unknown }>;
  };
  const game = catalog.games?.find(
    (g) => typeof g.live_word === 'string' && g.live_word.toLowerCase() === word.toLowerCase(),
  );
  if (
    !game ||
    typeof game.game_id !== 'string' ||
    game.game_id.length === 0 ||
    typeof game.word_key !== 'string' ||
    game.word_key.length === 0
  ) {
    return NextResponse.json({ error: 'Game not found in catalog.' }, { status: 404 });
  }

  const mmRes = await fetch(`${baseUrl}/v1/matchmake`, {
    method: 'POST',
    headers: { 'content-type': 'application/json', ...serviceTokenHeaders() },
    body: JSON.stringify(buildMatchmakeBody(game.game_id, game.word_key)),
    cache: 'no-store',
  });
  const payload: unknown = await mmRes.json().catch(() => null);

  if (mmRes.status === 503) {
    return NextResponse.json({ error: 'No game slots are available right now.' }, { status: 503 });
  }
  if (!mmRes.ok || !isLaunchTicket(payload)) {
    return NextResponse.json({ error: 'Launch ticket request failed.' }, { status: 502 });
  }

  // portal_uid is the portal session identity at this seam; the control
  // plane's exchange (PR1) binds the redeeming Firebase uid to it.
  const handle = randomBytes(32).toString('hex');
  launchHandleStore.mint({ ticket: payload, game_id: game.game_id, word, portal_uid: session.username });
  return NextResponse.json({ handle });
}
