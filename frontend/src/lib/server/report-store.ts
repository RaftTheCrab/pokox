// OD-4 P5 D4 — the portal-side report store: a player's report files one
// append-only case in the backend tree's `cases` table (migration
// 0003_cases_audit.sql, state 'open'), citing its evidence pointer in the
// case detail — `evidence_row_id` for chat (the portal chat row the reporter
// saw) or `manifest_cid` for scenes (the game's published release record).
//
// Two-tree discipline: the cases table is created by the backend migration
// tree (migrate.sh), never here — a missing table fails loudly instead of
// being created portal-side. All statements are parameterized; the case row
// carries no moderator identity (Moderator CoC §2/§4) — only the reporter's
// session-verified username, which is the report's own attribution.
//
// Dedupe (the one behavior, tested): the same reporter reporting the same
// evidence for the same game twice files ONE case — the retry returns the
// original case id with deduped: true. Distinct reporters each file their
// own case: a report spike is exactly the many-reporters signal review
// routing (tier 3) acts on, so cross-reporter reports must not collapse.
import { ensureSchema, getPool, withFreshRead } from './pg';

/** The signal value the report endpoint files under (cases.signal). */
export const REPORT_CASE_SIGNAL = 'player_report';

const REPORT_NOTE_CAP = 500;

const MANIFEST_CID_PATTERN = /^[0-9a-f]{64}$/;

export type ReportEvidence = { kind: 'chat'; evidenceRowId: string } | { kind: 'scene'; manifestCid: string };

export interface ReportInput {
  gameWord: string;
  /** The session-verified reporter (portal username). */
  reportedBy: string;
  evidence: ReportEvidence;
  note?: string;
}

export interface ReportResult {
  caseId: string;
  deduped: boolean;
}

export class ReportValidationError extends Error {}

export class ReportStoreUnavailableError extends Error {}

function evidencePointer(evidence: ReportEvidence): { type: string; pointer: string } {
  return evidence.kind === 'chat'
    ? { type: 'chat_row', pointer: evidence.evidenceRowId }
    : { type: 'manifest_cid', pointer: evidence.manifestCid };
}

function assertReportInput(input: ReportInput): void {
  if (!/^[a-z0-9-]{1,64}$/.test(input.gameWord)) {
    throw new ReportValidationError('Invalid game word');
  }
  if (input.reportedBy.trim().length === 0 || input.reportedBy.length > 32) {
    throw new ReportValidationError('Invalid reporter');
  }
  if (input.evidence.kind === 'chat') {
    // Chat row ids are bigserials surfaced as strings by the chat store.
    if (!/^\d{1,20}$/.test(input.evidence.evidenceRowId)) {
      throw new ReportValidationError('Invalid chat message reference');
    }
  } else if (!MANIFEST_CID_PATTERN.test(input.evidence.manifestCid)) {
    throw new ReportValidationError('Invalid manifest CID');
  }
  if (input.note !== undefined && input.note.length > REPORT_NOTE_CAP) {
    throw new ReportValidationError('Report note exceeds 500 characters');
  }
}

/**
 * Files one report case. Throws ReportValidationError for invalid input or
 * evidence that does not exist (a report must cite real evidence, never an
 * invented pointer), and ReportStoreUnavailableError when the backend
 * cases store is missing — the route maps both to honest status codes.
 */
export async function fileReport(input: ReportInput): Promise<ReportResult> {
  assertReportInput(input);
  await ensureSchema();

  const pool = getPool();
  // Loud existence check on the backend-tree store: never create it here
  // (two-tree discipline), never fall back to a portal-side shadow table.
  try {
    await pool.query('SELECT 1 FROM cases LIMIT 1');
  } catch (err) {
    if ((err as { code?: string }).code === '42P01') {
      throw new ReportStoreUnavailableError('cases table is missing (backend migrations not applied)');
    }
    throw err;
  }

  const { type: evidenceType, pointer } = evidencePointer(input.evidence);

  // Chat evidence must cite a real row of this game's history — the same
  // rows GET /api/games/[word]/chat served to the reporter.
  if (input.evidence.kind === 'chat') {
    const row = await pool.query(
      'SELECT 1 FROM portal.pokox_chat_messages WHERE id::text = $1 AND game_word = $2 LIMIT 1',
      [input.evidence.evidenceRowId, input.gameWord],
    );
    if (row.rows.length === 0) {
      throw new ReportValidationError('Reported chat message not found');
    }
  }

  const subject = `game:${input.gameWord}`;
  const detail = {
    evidence_type: evidenceType,
    evidence: pointer,
    game_word: input.gameWord,
    reported_by: input.reportedBy,
    ...(input.note !== undefined && input.note.trim().length > 0 ? { note: input.note.trim() } : {}),
  };

  // One transaction for the dedupe read and the insert; a rare same-report
  // race under READ COMMITTED inserts two rows rather than losing one — the
  // honest failure direction for evidence, and the duplicate is visible to
  // the reviewer as two identical cases.
  return withFreshRead(async (client) => {
    const existing = await client.query<{ id: number | string }>(
      `SELECT id FROM cases
        WHERE subject = $1 AND signal = $2 AND state = 'open'
          AND detail->>'reported_by' = $3
          AND detail->>'evidence_type' = $4
          AND detail->>'evidence' = $5
        LIMIT 1`,
      [subject, REPORT_CASE_SIGNAL, input.reportedBy, evidenceType, pointer],
    );
    if (existing.rows.length > 0) {
      return { caseId: String(existing.rows[0].id), deduped: true };
    }
    const inserted = await client.query<{ id: number | string }>(
      `INSERT INTO cases (subject, signal, detail, state) VALUES ($1, $2, $3, 'open') RETURNING id`,
      [subject, REPORT_CASE_SIGNAL, JSON.stringify(detail)],
    );
    return { caseId: String(inserted.rows[0].id), deduped: false };
  });
}
