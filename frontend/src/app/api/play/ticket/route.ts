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

  let gameId = '';
  try {
    const body = (await req.json()) as { game_id?: unknown };
    gameId = typeof body.game_id === 'string' ? body.game_id.trim() : '';
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }
  if (!gameId) {
    return NextResponse.json({ error: 'game_id is required.' }, { status: 400 });
  }

  // The catalog row's word_key is what the matchmake endpoint signs the ticket
  // against; it never involves client-supplied keys. The catalog read is
  // public, but the forward still presents the service token (OD-2 D1).
  const catalogRes = await fetch(`${baseUrl}/v1/catalog`, {
    headers: serviceTokenHeaders(),
    cache: 'no-store',
  });
  if (!catalogRes.ok) {
    return NextResponse.json({ error: 'Catalog is unavailable.' }, { status: 502 });
  }
  const catalog = (await catalogRes.json()) as { games?: Array<{ game_id?: unknown; word_key?: unknown }> };
  const game = catalog.games?.find((g) => g.game_id === gameId);
  if (!game || typeof game.word_key !== 'string' || game.word_key.length === 0) {
    return NextResponse.json({ error: 'Game not found in catalog.' }, { status: 404 });
  }

  const mmRes = await fetch(`${baseUrl}/v1/matchmake`, {
    method: 'POST',
    headers: { 'content-type': 'application/json', ...serviceTokenHeaders() },
    body: JSON.stringify(buildMatchmakeBody(gameId, game.word_key)),
    cache: 'no-store',
  });
  const payload: unknown = await mmRes.json().catch(() => null);

  if (mmRes.status === 503) {
    return NextResponse.json({ error: 'No game slots are available right now.' }, { status: 503 });
  }
  if (!mmRes.ok || !isLaunchTicket(payload)) {
    return NextResponse.json({ error: 'Launch ticket request failed.' }, { status: 502 });
  }

  return NextResponse.json(payload);
}
