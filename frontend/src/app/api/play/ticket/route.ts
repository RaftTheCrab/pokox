import { randomBytes } from 'node:crypto';
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import {
  buildMatchmakeBody,
  buildTicketsStoreBody,
  controlPlaneBaseUrl,
  isLaunchTicket,
  webControlPlaneHeaders,
} from '@/lib/games/ticket';
import { forwardedPlayerHeaders } from '@/lib/server/sub-identity';
import { isValidGameWord } from '@/lib/launcher/protocol';

// OD-3 D3: this route is the Join front door. A signed-in click sends the
// word; the portal resolves it against the registry catalog, matchmakes,
// mints a single-use opaque handle, and registers the ticket with the
// control plane's /v1/tickets/store (service tier) — the exchange-side
// store lives there, next to /v1/tickets/exchange. The browser only ever
// sees the handle — no ticket, no secret crosses the wire here.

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
    headers: webControlPlaneHeaders(),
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
    // OD-5 D3 (T-1): firebase-tier forward — the MACed sub-identity gives the
    // player their own rate bucket instead of the shared service one.
    headers: { 'content-type': 'application/json', ...forwardedPlayerHeaders(session) },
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

  // portal_uid must be the Firebase uid (claims.sub): the control plane's
  // exchange refuses anything else with 403. Legacy sessions without a uid
  // must re-authenticate rather than minting a doomed launch handle.
  if (!session.uid) {
    return NextResponse.json({ error: 'Please sign in again before playing.' }, { status: 401 });
  }
  const portalUid = session.uid;
  const handle = randomBytes(32).toString('hex');
  const storeRes = await fetch(`${baseUrl}/v1/tickets/store`, {
    method: 'POST',
    headers: { 'content-type': 'application/json', ...webControlPlaneHeaders() },
    body: JSON.stringify(buildTicketsStoreBody(handle, word, portalUid, payload)),
    cache: 'no-store',
  });
  if (!storeRes.ok) {
    return NextResponse.json({ error: 'Launch ticket request failed.' }, { status: 502 });
  }
  return NextResponse.json({ handle });
}
