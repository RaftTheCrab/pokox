// OD-4 D4 — the portal-side report endpoint: the first leg of the
// moderation loop. A signed-in player files one append-only case (backend
// `cases` table, state 'open') citing real evidence — a chat row id for
// lobby messages, the game's published manifest CID for scenes. The ops
// read path (GET /v1/moderation/cases on the control plane) is how a human
// sees it; no console, no moderator identity on the row.
//
// Guards, in order: CSRF (every mutating route's guard), match tier per
// docs/plan/27 §2.2 (a report is a player action; per user, IP fallback),
// then session. A rate-limited flood costs zero store writes; the
// emit-once trip (justTripped) records one moderation event for the flood
// itself, mirroring the chat route's PR #28 hook.
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import {
  clientIpFrom,
  enforceRateLimit,
  hitRateLimit,
  rateLimitedResponse,
} from '@/lib/security/rate-limit';
import { controlPlaneBaseUrl, serviceTokenHeaders } from '@/lib/games/ticket';
import { recordModerationEvent } from '@/lib/server/moderation-store';
import {
  fileReport,
  ReportValidationError,
} from '@/lib/server/report-store';

interface ReportRouteContext {
  params: Promise<{ word: string }>;
}

// Detector identity for report floods (same convention as the chat hook:
// lowercase category, reason_code = MOD_<CATEGORY>).
const REPORT_FLOOD_SOURCE = 'portal_report_flood';
const REPORT_FLOOD_CATEGORY = 'spam';

const REPORT_KINDS = ['chat', 'scene'] as const;

export async function POST(request: Request, context: ReportRouteContext) {
  if (!isSameOriginRequest(request)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const { word } = await context.params;
  const identity = session?.username ?? clientIpFrom(request);
  const decision = hitRateLimit('match', identity);
  if (!decision.allowed) {
    if (decision.justTripped) {
      // Emit-once per window: a flood of reports is itself a moderation
      // signal, but must not amplify into one event row per blocked request.
      try {
        await recordModerationEvent({
          source: REPORT_FLOOD_SOURCE,
          gameWord: word.slice(0, 64),
          suspectUids: [],
          suspectUsernames: session ? [session.username] : [],
          evidenceRowId: null,
          category: REPORT_FLOOD_CATEGORY,
        });
      } catch (error) {
        // The audit sink must never fail the abuse block; surface for ops.
        console.error('moderation event write failed:', error);
      }
    }
    return rateLimitedResponse(decision.retryAfterSec);
  }
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let payload: unknown;
  try {
    payload = await request.json();
  } catch {
    return NextResponse.json({ error: 'Malformed request body' }, { status: 400 });
  }
  const body = payload as { kind?: unknown; message_id?: unknown; note?: unknown };
  if (typeof body.kind !== 'string' || !(REPORT_KINDS as readonly string[]).includes(body.kind)) {
    return NextResponse.json({ error: 'kind must be "chat" or "scene".' }, { status: 400 });
  }
  if (body.note !== undefined && typeof body.note !== 'string') {
    return NextResponse.json({ error: 'Malformed request body' }, { status: 400 });
  }

  // Evidence resolution — the report must cite a real pointer, so the route
  // resolves it server-side; the client never supplies a raw pointer.
  let evidence;
  if (body.kind === 'chat') {
    if (typeof body.message_id !== 'string' || body.message_id.length === 0) {
      return NextResponse.json({ error: 'message_id is required to report a chat message.' }, { status: 400 });
    }
    evidence = { kind: 'chat' as const, evidenceRowId: body.message_id };
  } else {
    const manifestCid = await resolveManifestCid(word);
    if (!manifestCid.ok) {
      return NextResponse.json({ error: manifestCid.error }, { status: manifestCid.status });
    }
    evidence = { kind: 'scene' as const, manifestCid: manifestCid.manifestCid };
  }

  try {
    const result = await fileReport({
      gameWord: word,
      reportedBy: session.username,
      evidence,
      note: body.note,
    });
    return NextResponse.json(
      { reported: true, case_id: result.caseId, deduped: result.deduped },
      { status: result.deduped ? 200 : 201 },
    );
  } catch (error) {
    if (error instanceof ReportValidationError) {
      return NextResponse.json({ error: error.message }, { status: 400 });
    }
    // Infrastructure failure (including the missing-backend-store case):
    // honest 502, no report, no partial row.
    return NextResponse.json({ error: 'Report store unavailable.' }, { status: 502 });
  }
}

/**
 * Resolves the game's published manifest CID from the control plane (the
 * public manifest read, presented with the service token like every portal
 * forward). A game that is not in the registry — or a control plane that is
 * not configured — leaves nothing to cite: 404 / 503, zero writes.
 */
async function resolveManifestCid(
  word: string,
): Promise<{ ok: true; manifestCid: string } | { ok: false; status: number; error: string }> {
  const baseUrl = controlPlaneBaseUrl();
  if (!baseUrl) {
    return { ok: false, status: 503, error: 'Report service is not configured.' };
  }
  const res = await fetch(`${baseUrl}/v1/games/${encodeURIComponent(word)}/manifest`, {
    headers: serviceTokenHeaders(),
    cache: 'no-store',
  });
  if (res.status === 404) {
    return { ok: false, status: 404, error: 'Game not found in catalog.' };
  }
  if (!res.ok) {
    return { ok: false, status: 502, error: 'Report service unavailable.' };
  }
  const record = (await res.json()) as { manifest_cid?: unknown };
  if (typeof record.manifest_cid !== 'string' || record.manifest_cid.length === 0) {
    return { ok: false, status: 404, error: 'Game not found in catalog.' };
  }
  return { ok: true, manifestCid: record.manifest_cid };
}
