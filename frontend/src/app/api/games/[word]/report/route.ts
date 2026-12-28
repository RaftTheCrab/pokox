import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, hitRateLimit, rateLimitedResponse } from '@/lib/security/rate-limit';
import { controlPlaneBaseUrl, webControlPlaneHeaders } from '@/lib/games/ticket';
import {
  ReportStoreUnavailableError,
  ReportValidationError,
  fileReport,
  type ReportEvidence,
} from '@/lib/server/report-store';
import { recordModerationEvent } from '@/lib/server/moderation-store';

interface GameWordRouteContext {
  params: Promise<{ word: string }>;
}

/**
 * OD-4 D4 portal report BFF. Chat evidence cites the message row id the
 * reporter saw; scene evidence is resolved server-side — the route fetches
 * the game's published manifest CID from the control plane with the service
 * token, never trusting a client-supplied pointer.
 */
export async function POST(req: Request, { params }: GameWordRouteContext) {
  const { word } = await params;
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  // Match tier (plan 27 §2.2): each report can fan out to a control-plane
  // read plus a case write.
  const decision = hitRateLimit('match', session?.username ?? clientIpFrom(req));
  if (!decision.allowed) {
    // Emit-once flood event, non-fatal: the abuse block still returns 429.
    if (decision.justTripped) {
      try {
        await recordModerationEvent({
          source: 'portal_report_flood',
          gameWord: word,
          suspectUids: [],
          suspectUsernames: session ? [session.username] : [],
          evidenceRowId: null,
          category: 'spam',
        });
      } catch (error) {
        console.error('[report] flood moderation event failed:', error);
      }
    }
    return rateLimitedResponse(decision.retryAfterSec);
  }
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { kind?: unknown; message_id?: unknown; note?: unknown };
  try {
    body = (await req.json()) as { kind?: unknown; message_id?: unknown; note?: unknown };
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const kind = body.kind;
  if (kind !== 'chat' && kind !== 'scene') {
    return NextResponse.json({ error: 'kind must be "chat" or "scene".' }, { status: 400 });
  }
  const messageId = typeof body.message_id === 'string' ? body.message_id : '';
  if (kind === 'chat' && messageId.length === 0) {
    return NextResponse.json({ error: 'message_id is required to report a chat message.' }, { status: 400 });
  }

  let evidence: ReportEvidence;
  if (kind === 'chat') {
    evidence = { kind: 'chat', evidenceRowId: messageId };
  } else {
    const baseUrl = controlPlaneBaseUrl();
    if (!baseUrl) {
      return NextResponse.json({ error: 'Control plane is not configured.' }, { status: 503 });
    }
    try {
      // The manifest read doubles as the game-existence check: the control
      // plane 404s words that are not in the registry catalog.
      const manifestRes = await fetch(`${baseUrl}/v1/games/${encodeURIComponent(word)}/manifest`, {
        headers: webControlPlaneHeaders(),
        cache: 'no-store',
      });
      if (!manifestRes.ok) {
        return NextResponse.json({ error: 'Game not found in catalog.' }, { status: 404 });
      }
      const manifest = (await manifestRes.json()) as { manifest_cid?: unknown };
      if (typeof manifest.manifest_cid !== 'string' || manifest.manifest_cid.length === 0) {
        return NextResponse.json({ error: 'Manifest is unavailable.' }, { status: 502 });
      }
      evidence = { kind: 'scene', manifestCid: manifest.manifest_cid };
    } catch (error) {
      console.error('[report] manifest resolution failed:', error);
      return NextResponse.json({ error: 'Control plane is unavailable.' }, { status: 502 });
    }
  }

  const note = typeof body.note === 'string' ? body.note : undefined;
  try {
    const result = await fileReport({
      gameWord: word,
      reportedBy: session.username,
      evidence,
      note,
    });
    return NextResponse.json(
      { reported: true, case_id: result.caseId, deduped: result.deduped },
      { status: result.deduped ? 200 : 201 },
    );
  } catch (error) {
    if (error instanceof ReportValidationError) {
      return NextResponse.json({ error: error.message }, { status: 400 });
    }
    if (error instanceof ReportStoreUnavailableError) {
      return NextResponse.json({ error: 'Report store unavailable.' }, { status: 502 });
    }
    throw error;
  }
}
