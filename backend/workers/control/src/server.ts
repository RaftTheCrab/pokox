import { createHmac, createHash, randomBytes, timingSafeEqual } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync, existsSync } from 'node:fs';
import { createServer, type IncomingMessage, type ServerResponse } from 'node:http';
import { join, resolve } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { PresenceTtlStore } from './presence-store.ts';
import { RateLimitStore, type RateLimitStoreLike } from './rate-limit.ts';
import { isValidHandle, isStoredLaunchTicket, TicketHandleStore, type StoredLaunchTicket } from './ticket-handle-store.ts';
import { deriveServiceToken } from './auth.ts';
import { enforceRoutePolicy } from './guard.ts';
import { deriveSubIdentityKey, SubIdentityVerifier, type NonceReplayStore } from './sub-identity.ts';
import { createPgModerationSource, type ModerationSource } from './moderation-source.ts';
import { createPgPlayerSource, type PlayerSource } from './player-source.ts';
import { resolveOfficialBadges } from './badges.ts';
import { createValkeyClient, type ValkeyModuleLike } from '../../../storage/valkey/client/create-valkey-client.ts';
import { ValkeyRateLimitStore } from '../../../storage/valkey/ratelimit/valkey-rate-limit-store.ts';
import { releaseStatusFor, routeSubmission, parseDeclaredReviewSignals, type ReviewDecision } from './review-routing.ts';
import { signReleaseRecord } from './release-sig.ts';
import { ExchangeStore, pgExchangeSql, type ExchangeError, type ExchangeSql } from './exchange/exchange-store.ts';
import { canExecutePokoinsTx } from './exchange/legal-gate.ts';

export interface ControlPlaneConfig {
  port?: number;
  dbPath?: string;
  r2Dir: string;
  d1SchemaDir: string;
  ticketSecret: string;
  /**
   * D4 (OD-5): the release-record signing secret (Ed25519 seed material).
   * Independent of the ticket secret on purpose — one secret's compromise
   * must not forge release records (and vice versa). Falls back to the
   * ticket secret (still domain-separated through the seed KDF) only for
   * tests and dev boots; production sets POKO_RELEASE_SECRET.
   */
  releaseSecret?: string;
  /**
   * Injectable clock for the rate-limit windows (unix ms), matching
   * PresenceTtlStore's injected-clock pattern; defaults to the real time.
   */
  now?: () => number;
  /**
   * D1 (OD-5): interval between dead-slot sweeps in ms. Defaults to 60 000 —
   * aligned with the 60 s heartbeat TTL the matchmake SELECT enforces.
   * Tests inject a short interval (and an injected clock) to drive the
   * sweeper deterministically.
   */
  deadSlotSweepMs?: number;
  /**
   * D4: read-only view over the moderation stores (portal.moderation_events
   * + the backend `cases` table). Unset — the default — means the ops read
   * routes answer 503 fail-closed; a fake empty list is never served.
   */
  moderationSource?: ModerationSource;
  /**
   * Shared Postgres view over portal.* tables (favorites, DMs, communities,
   * support tickets) consumed by Web, Client, and Studio. Unset -> 503
   * fail-closed (never serves fake empty data).
   */
  playerSource?: PlayerSource;
  /**
   * OD-4 P5 D2: Postgres access for the Exchange routes (the ledger tables
   * live in the backend migration tree). The control plane itself stays
   * dependency-free — the pg pool is built by the caller and handed in here;
   * without it the exchange routes answer 503 (fail closed, never a fake
   * book).
   */
  exchange?: { sql: ExchangeSql };
  /**
   * OD-5 D4 (T-2): the rate store behind the /v1/* guard. Unset — the
   * default — keeps the per-process in-memory store, exactly as before D4;
   * the entrypoint hands in a Valkey-backed one when POKOX_VALKEY_URI is
   * set (the row-11 fix). The connection is built by the caller, mirroring
   * `exchange`.
   */
  rateLimits?: RateLimitStoreLike;
  /** Optional shared cross-node nonce replay store (Valkey SET NX PX) for SubIdentityVerifier. */
  nonceReplay?: NonceReplayStore;
}

interface JsonBody {
  [key: string]: unknown;
}

function json(res: ServerResponse, status: number, payload: unknown, extraHeaders: Record<string, string> = {}): void {
  const body = JSON.stringify(payload);
  res.writeHead(status, {
    'content-type': 'application/json; charset=utf-8',
    'content-length': Buffer.byteLength(body).toString(),
    'x-content-type-options': 'nosniff',
    'cache-control': 'no-store',
    ...extraHeaders,
  });
  res.end(body);
}

async function readBytes(req: IncomingMessage, maxBytes = 16 * 1024 * 1024): Promise<Buffer> {
  const chunks: Buffer[] = [];
  let total = 0;
  for await (const chunk of req) {
    const buf = Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk);
    total += buf.length;
    if (total > maxBytes) {
      throw new Error('payload_too_large');
    }
    chunks.push(buf);
  }
  return Buffer.concat(chunks);
}

async function readJson(req: IncomingMessage): Promise<JsonBody> {
  const raw = await readBytes(req, 1024 * 1024);
  if (raw.length === 0) return {};
  const parsed = JSON.parse(raw.toString('utf8'));
  if (typeof parsed !== 'object' || parsed === null || Array.isArray(parsed)) {
    throw new Error('expected_json_object');
  }
  return parsed as JsonBody;
}

function sha256Hex(buf: Buffer | string): string {
  return createHash('sha256').update(buf).digest('hex');
}

function isValidWord(word: string): boolean {
  if (word.length < 3 || word.length > 24) return false;
  return /^[\p{L}\p{N}!?\-_]+$/u.test(word);
}

function isValidCid(cid: string): boolean {
  return /^[0-9a-f]{64}$/.test(cid);
}

function safeDecodeURIComponent(value: string): string | null {
  try {
    return decodeURIComponent(value);
  } catch {
    return null;
  }
}

/**
 * The mirror's slot-state contract (P4 D2): the control plane stores and
 * selects on ready/draining/dead; cold/waking stay host-internal and are
 * never sent on the wire.
 */
const SLOT_STATES = ['ready', 'draining', 'dead'] as const;

/**
 * D4: the takedowns.reason CHECK vocabulary (d1 migration 0003) —
 * takedown_gate.py's reason map ('dmca', 'legal_order', 'tos_violation')
 * plus the operator reasons ('malware', 'owner_request'). The route refuses
 * anything else with these machine codes.
 */
const TAKEDOWN_REASONS = ['dmca', 'legal_order', 'tos_violation', 'malware', 'owner_request'] as const;

/** takedown_gate.py's EXCHANGE_REFUND_BASIS_POINTS: last price minus 15%. */
const TAKEDOWN_REFUND_BASIS_POINTS = 8500;

function parseStringArrayField(value: unknown): string[] {
  if (typeof value !== 'string' || value.length === 0) return [];
  try {
    const parsed: unknown = JSON.parse(value);
    if (!Array.isArray(parsed)) return [];
    return parsed.filter((v): v is string => typeof v === 'string');
  } catch {
    return [];
  }
}

interface PublishMetadata {
  title: string | null;
  description: string | null;
  artwork_cid: string | null;
  category: string | null;
  /** JSON-encoded string arrays, or null when absent. */
  tags: string | null;
  platforms: string | null;
}

const METADATA_LIMITS = {
  title: 120,
  description: 1000,
  category: 64,
  maxTags: 32,
  tagLength: 64,
  maxPlatforms: 16,
  platformLength: 32,
} as const;

/**
 * Validates and normalizes the optional display metadata a publish may
 * carry (P4 D1). Absent fields stay null and later publishes that omit
 * them keep whatever an earlier publish set. Returns the failing field
 * name so the route can answer 400 with a useful, honest error.
 */
function extractPublishMetadata(body: JsonBody): { ok: true; metadata: PublishMetadata } | { ok: false; field: string } {
  const trimmedString = (value: unknown): string | null => {
    if (value === undefined || value === null) return null;
    if (typeof value !== 'string') return null;
    const trimmed = value.trim();
    return trimmed.length > 0 ? trimmed : null;
  };

  const title = trimmedString(body.title);
  if (body.title !== undefined && body.title !== null && title === null) return { ok: false, field: 'title' };
  if (title !== null && title.length > METADATA_LIMITS.title) return { ok: false, field: 'title' };

  const description = trimmedString(body.description);
  if (body.description !== undefined && body.description !== null && description === null) {
    return { ok: false, field: 'description' };
  }
  if (description !== null && description.length > METADATA_LIMITS.description) {
    return { ok: false, field: 'description' };
  }

  const artworkCid = trimmedString(body.artwork_cid);
  if (body.artwork_cid !== undefined && body.artwork_cid !== null && artworkCid === null) {
    return { ok: false, field: 'artwork_cid' };
  }
  if (artworkCid !== null && !isValidCid(artworkCid)) return { ok: false, field: 'artwork_cid' };

  const category = trimmedString(body.category);
  if (body.category !== undefined && body.category !== null && category === null) {
    return { ok: false, field: 'category' };
  }
  if (category !== null && category.length > METADATA_LIMITS.category) return { ok: false, field: 'category' };

  const stringArray = (
    value: unknown,
    field: string,
    maxItems: number,
    itemLength: number,
  ): { ok: true; encoded: string | null } | { ok: false; field: string } => {
    if (value === undefined || value === null) return { ok: true, encoded: null };
    if (!Array.isArray(value)) return { ok: false, field };
    if (value.length > maxItems) return { ok: false, field };
    for (const item of value) {
      if (typeof item !== 'string' || item.trim().length === 0 || item.trim().length > itemLength) {
        return { ok: false, field };
      }
    }
    if (value.length === 0) return { ok: true, encoded: null };
    return { ok: true, encoded: JSON.stringify(value.map((v) => String(v).trim())) };
  };

  const tags = stringArray(body.tags, 'tags', METADATA_LIMITS.maxTags, METADATA_LIMITS.tagLength);
  if (!tags.ok) return tags;
  const platforms = stringArray(body.platforms, 'platforms', METADATA_LIMITS.maxPlatforms, METADATA_LIMITS.platformLength);
  if (!platforms.ok) return platforms;

  return {
    ok: true,
    metadata: {
      title,
      description,
      artwork_cid: artworkCid,
      category,
      tags: tags.encoded,
      platforms: platforms.encoded,
    },
  };
}

function computeWordKey(salt: Buffer, word: string): Buffer {
  return createHmac('sha256', salt).update(word, 'utf8').digest().subarray(0, 16);
}

/**
 * Reads a stored chunk and re-verifies it against its CID. Returns null when
 * the chunk was never PUT or when the stored bytes no longer hash to the CID
 * (disk corruption or substitution — PUT guarantees the bytes were right on
 * arrival, so a divergence here is caught at every later read).
 */
function readVerifiedChunk(r2Dir: string, cid: string): Buffer | null {
  const chunkPath = join(r2Dir, `${cid}.chunk`);
  if (!existsSync(chunkPath)) return null;
  const data = readFileSync(chunkPath);
  return sha256Hex(data) === cid ? data : null;
}

function isValidMeshKey(key: string): boolean {
  return key.length >= 1 && key.length <= 64 && /^[\p{L}\p{N}_-]+$/u.test(key);
}

/**
 * D3: validates the optional asset manifest — mesh asset key -> chunk CID.
 * Every referenced chunk must already be stored and hash-verify against its
 * CID, so a published manifest can never point at missing or substituted
 * bytes. Returns the JSON-serializable mapping or the failing field so the
 * route answers 400 with an honest error and writes nothing.
 */
function extractAssetManifest(
  body: JsonBody,
  r2Dir: string,
): { ok: true; manifest: Record<string, string> | null } | { ok: false; error: string; key?: string } {
  if (body.asset_manifest === undefined || body.asset_manifest === null) return { ok: true, manifest: null };
  const raw = body.asset_manifest;
  if (typeof raw !== 'object' || raw === null || Array.isArray(raw)) {
    return { ok: false, error: 'invalid_asset_manifest' };
  }
  const entries = Object.entries(raw as Record<string, unknown>);
  if (entries.length > 256) return { ok: false, error: 'invalid_asset_manifest' };
  const manifest: Record<string, string> = {};
  for (const [key, value] of entries) {
    if (!isValidMeshKey(key)) return { ok: false, error: 'invalid_asset_manifest', key };
    if (typeof value !== 'string' || !isValidCid(value)) {
      return { ok: false, error: 'invalid_asset_manifest', key };
    }
    if (!readVerifiedChunk(r2Dir, value)) {
      return { ok: false, error: 'chunk_not_found', key };
    }
    manifest[key] = value;
  }
  return { ok: true, manifest };
}

export function signLaunchTicket(
  ticket: {
    session_id: string;
    slot_id: string;
    game_id: string;
    word_key: string;
    issued_at: number;
    expires_at: number;
  },
  secret: string,
): string {
  const text =
    `poko-launch 1\n${ticket.session_id}\n${ticket.slot_id}\n` +
    `${ticket.game_id}\n${ticket.word_key}\n${ticket.issued_at}\n${ticket.expires_at}\n`;
  return createHmac('sha256', secret).update(text, 'utf8').digest().subarray(0, 8).toString('hex');
}

/**
 * P6 D3 (P0-2): the boot secret. Production refuses to start without
 * POKO_TICKET_SECRET — the host's own refusal (server/host/main.cpp) —
 * instead of silently booting with the committed dev constant. The dev
 * default exists only behind the explicit POKOX_DEV_MODE=1 flag.
 */
export function resolveBootSecret(env: {
  POKO_TICKET_SECRET?: string | undefined;
  POKOX_DEV_MODE?: string | undefined;
}): { ok: true; secret: string; devDefault: boolean } | { ok: false; error: 'missing_secret' } {
  const secret = (env.POKO_TICKET_SECRET ?? '').trim();
  if (secret.length > 0) return { ok: true, secret, devDefault: false };
  if ((env.POKOX_DEV_MODE ?? '').trim() === '1') {
    return { ok: true, secret: 'dev_local_secret_change_me', devDefault: true };
  }
  return { ok: false, error: 'missing_secret' };
}

/** The account id the /v1/auth/session mint derives from a Firebase subject. */
export function accountForFirebaseSub(sub: string): string {
  return `u_${sha256Hex(sub).slice(0, 12)}`;
}

/**
 * P6 D3 (P0-3): the wallet read is owner-only. The path may name the caller
 * either by Firebase subject or by the account id minted from it — a
 * cross-uid read is refused by the route. The service-token override in the
 * guard remains the only cross-account path.
 */
export function walletOwnerMatch(pathUserId: string, claimsSub: string): boolean {
  return pathUserId === claimsSub || pathUserId === accountForFirebaseSub(claimsSub);
}

/**
 * P6 D3 (P1-2): Postgres TLS is verified by default. The one opt-out is the
 * explicit libpq `sslmode=disable` statement in the DSN itself (hermetic
 * test databases); the caller logs the disabled state at boot.
 */
export function pgTlsOptions(uri: string): { ssl: { rejectUnauthorized: boolean } | undefined; verificationDisabled: boolean } {
  if (/sslmode=disable/.test(uri)) return { ssl: undefined, verificationDisabled: true };
  return { ssl: { rejectUnauthorized: true }, verificationDisabled: false };
}

/**
 * OD-5 D2: the exchange pool's max connection count. Unset (or not a positive
 * integer) keeps today's posture — 2 — so a deployment opts into a wider pool
 * explicitly; a broken value is logged loudly, never silently ignored.
 */
export function pgPoolMax(raw: string | undefined): number {
  if (raw === undefined || raw === '') return 2;
  const parsed = Number(raw);
  if (!Number.isInteger(parsed) || parsed < 1) {
    console.error(`POKOX_PG_POOL_MAX=${JSON.stringify(raw)} is not a positive integer — falling back to 2`);
    return 2;
  }
  return parsed;
}

/**
 * Exchange refusals map to honest statuses: 400 for malformed orders, 403 for
 * caller-gate refusals (zero writes happened — the gate is read-only), 404 for
 * unknown resources, 409 for domain rejections (zero writes — every check
 * precedes the insert, and any late rejection rolls the transaction back).
 */
const EXCHANGE_ERROR_STATUS: Record<ExchangeError, number> = {
  unknown_account: 403,
  exchange_disabled: 403,
  age_restricted: 403,
  device_trust_required: 403,
  p2p_transfer_blocked: 403,
  daily_tx_limit: 403,
  not_listing_seller: 403,
  unknown_game: 404,
  unknown_case: 404,
  invalid_order: 400,
  bad_price: 400,
  insufficient_balance: 409,
  duplicate: 409,
  breaker_tripped: 409,
  position_cap: 409,
  listing_not_open: 409,
  ledger_rejected: 409,
};

/** G5 step-up: the bound device fingerprint rides this header. */
const DEVICE_FINGERPRINT_HEADER = 'x-pokox-device';

function deviceFingerprintOf(req: { headers: Record<string, unknown> }): string {
  const presented = req.headers[DEVICE_FINGERPRINT_HEADER];
  const value = Array.isArray(presented) ? presented[0] : presented;
  return typeof value === 'string' ? value.trim() : '';
}

export function initDatabase(db: DatabaseSync, d1SchemaDir: string): void {
  db.exec(`
    CREATE TABLE IF NOT EXISTS schema_migrations (
      name TEXT PRIMARY KEY,
      applied_at INTEGER NOT NULL
    );
  `);
  const migrations = [
    '0001_word_reservations.sql',
    '0002_release_registry.sql',
    '0003_takedowns.sql',
    '0004_game_display_metadata.sql',
    '0005_asset_manifest.sql',
    '0006_release_audit_immutable.sql',
  ];
  // Migrations that predate the schema_migrations marker itself: a database
  // created before the marker existed (tables present, marker empty) is
  // stamped only for these, so anything added later still runs against it.
  // Marking the whole current list here would silently skip new migrations.
  const preMarkerMigrations = migrations.slice(0, 3);
  const hasAnyMigration = db.prepare('SELECT 1 FROM schema_migrations LIMIT 1').get();
  const hasWordReservations = db
    .prepare("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'word_reservations'")
    .get();
  const markMigration = db.prepare('INSERT OR IGNORE INTO schema_migrations (name, applied_at) VALUES (?, ?)');
  if (!hasAnyMigration && hasWordReservations) {
    const nowSec = Math.floor(Date.now() / 1000);
    for (const file of preMarkerMigrations) {
      markMigration.run(file, nowSec);
    }
  }

  const hasMigration = db.prepare('SELECT 1 FROM schema_migrations WHERE name = ?');
  for (const file of migrations) {
    if (hasMigration.get(file)) continue;
    const sql = readFileSync(join(d1SchemaDir, file), 'utf8');
    db.exec(sql);
    markMigration.run(file, Math.floor(Date.now() / 1000));
  }

  db.exec(`
    CREATE TABLE IF NOT EXISTS slot_registry (
      slot_id TEXT PRIMARY KEY,
      game_id TEXT NOT NULL,
      region TEXT NOT NULL,
      host_addr TEXT NOT NULL,
      udp_port INTEGER NOT NULL,
      ws_port INTEGER NOT NULL,
      ccu INTEGER NOT NULL DEFAULT 0,
      max_ccu INTEGER NOT NULL DEFAULT 20,
      state TEXT NOT NULL DEFAULT 'ready',
      heartbeat_at INTEGER NOT NULL
    );

    CREATE TABLE IF NOT EXISTS local_ledger (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      tx_id TEXT NOT NULL,
      account_id TEXT NOT NULL,
      delta_pokoins INTEGER NOT NULL,
      reason TEXT NOT NULL,
      idem_key TEXT NOT NULL,
      created_at INTEGER NOT NULL,
      UNIQUE (idem_key, account_id)
    );
  `);
}

/**
 * D1 (OD-5): mark every slot that has not beaten its heart within the 60 s
 * TTL as 'dead'. Called by the periodic sweeper in createControlPlaneServer;
 * exported so tests can drive a sweep deterministically. Returns the number
 * of rows the sweep transitioned.
 */
export function sweepDeadSlots(db: DatabaseSync, nowSec: number): number {
  return Number(
    db
      .prepare(
        `UPDATE slot_registry SET state = 'dead' WHERE state != 'dead' AND (? - heartbeat_at) > 60`,
      )
      .run(nowSec).changes,
  );
}

export function createControlPlaneServer(cfg: ControlPlaneConfig) {
  mkdirSync(cfg.r2Dir, { recursive: true });
  const db = new DatabaseSync(cfg.dbPath ?? ':memory:');
  initDatabase(db, cfg.d1SchemaDir);

  const presence = new PresenceTtlStore();
  // OD-5 D4 (T-2): the caller's store (Valkey-backed) when wired; the
  // per-process in-memory store stays the default — local dev and the
  // hermetic suite never need a redis dependency.
  const rateLimits = cfg.rateLimits ?? new RateLimitStore();
  const nowMs = cfg.now ?? (() => Date.now());
  const ticketHandles = new TicketHandleStore(60, () => Math.floor(nowMs() / 1000));
  const serviceToken = deriveServiceToken(cfg.ticketSecret);
  // OD-5 D3 (T-1): the guard verifies the portal's MACed sub-identity with a
  // key domain-separated from the service token — same secret, two derivations.
  const subIdentities = new SubIdentityVerifier(
    deriveSubIdentityKey(cfg.ticketSecret),
    undefined,
    cfg.nonceReplay,
  );
  // D1 (OD-5): stale slots are reaped on a schedule, not on every matchmake
  // call — the per-call UPDATE made the 503 no_ready_slot path pay a SQLite
  // write under load. Correctness never depends on the sweeper running: the
  // matchmake SELECT's own (now - heartbeat_at) <= 60 filter keeps an
  // expired-but-unswept slot unselectable until the sweep marks it dead.
  const deadSlotSweepMs = cfg.deadSlotSweepMs ?? 60_000;
  const deadSlotSweeper = setInterval(
    () => sweepDeadSlots(db, Math.floor(nowMs() / 1000)),
    deadSlotSweepMs,
  );
  const exchangeStore = cfg.exchange ? new ExchangeStore(cfg.exchange.sql) : null;
  const requireExchange = (): ExchangeStore | null => {
    if (!exchangeStore) {
      // Fail closed: without Postgres wiring the exchange serves nothing —
      // never a fake book, never a half-order.
      return null;
    }
    return exchangeStore;
  };

  const server = createServer(async (req, res) => {
    const method = req.method ?? 'GET';
    const url = new URL(req.url ?? '/', 'http://localhost');
    const path = url.pathname;
    const rawReqId = req.headers['x-request-id'];
    const reqIdCandidate = (Array.isArray(rawReqId) ? rawReqId[0] : rawReqId)?.trim();
    const requestId = reqIdCandidate && /^[A-Za-z0-9_-]{1,64}$/.test(reqIdCandidate)
      ? reqIdCandidate
      : randomBytes(6).toString('hex');
    res.setHeader('x-request-id', requestId);
    // Every server-side clock read (heartbeat expiry, ticket TTL, session
    // and ticket timestamps) derives from the one injected clock, so tests
    // drive the whole surface deterministically.
    const nowSec = Math.floor(nowMs() / 1000);

    // OD-2 D1: the one seam check (D1-a) — auth requirement and rate tier for
    // every route, resolved from the policy table before any route runs.
    const guard = await enforceRoutePolicy(req, method, path, {
      serviceToken,
      rateLimits,
      nowMs: nowMs(),
      subIdentities,
    });
    if (guard.kind === 'rejected') {
      if (process.env.POKOX_SECURITY_LOG === '1') {
        console.warn(
          JSON.stringify({
            event: 'guard_rejected',
            request_id: requestId,
            method,
            path,
            status: guard.status,
            error: guard.body.error,
            ip: req.socket.remoteAddress ?? 'unknown',
          }),
        );
      }
      const headers: Record<string, string> = {};
      if (guard.retryAfterSec !== undefined) headers['retry-after'] = String(guard.retryAfterSec);
      return json(res, guard.status, guard.body, headers);
    }
    // Verified Firebase claims (when the route's policy required one) ride
    // the decision — routes read them from here, never from the raw request.
    const firebaseClaims = guard.kind === 'allowed' ? guard.claims : undefined;

    try {
      if (method === 'GET' && path === '/health') {
        return json(res, 200, { ok: true, service: 'pokox-control-plane', now: nowSec });
      }

      // 1. Auth session (D1-d override): verifies the presented Firebase ID
      // token — the same credential the portal verifies — and returns the
      // session mapping. The bare-handle mint is gone; without a valid token
      // the seam guard has already answered 401.
      if (method === 'POST' && path === '/v1/auth/session') {
        const body = await readJson(req);
        const handle = typeof body.handle === 'string' ? body.handle.trim() : '';
        if (handle.length < 2 || handle.length > 32) {
          return json(res, 400, { error: 'invalid_handle' });
        }
        const claims = firebaseClaims;
        if (!claims) {
          // Unreachable when the seam guard ran (it 401s first); kept as the
          // fail-closed backstop so no code path mints without verification.
          return json(res, 401, { error: 'unauthorized' });
        }
        const trust = 'Basic';
        const userId = `u_${sha256Hex(claims.sub).slice(0, 12)}`;
        const exp = nowSec + 1800;
        const payload = `${userId}.${trust}.${exp}`;
        // P6 D5 (P1-3): the signature is the FULL HMAC hex. A 16-hex-char
        // (64-bit) MAC is brute-forceable offline against a known payload,
        // and no consumer needs the short form.
        const sig = createHmac('sha256', cfg.ticketSecret).update(payload).digest('hex');
        return json(res, 200, {
          user_id: userId,
          handle,
          trust,
          session_token: `${payload}.${sig}`,
          expires_at: exp,
        });
      }

      // 2. Catalog (active games excluding takedowns, with display metadata)
      if (method === 'GET' && path === '/v1/catalog') {
        const rows = db
          .prepare(
            `SELECT g.game_id, g.developer_id, g.live_word, g.live_position, g.live_generation,
                    g.title, g.description, g.artwork_cid, g.category, g.tags, g.platforms,
                    r.manifest_cid, r.pkb_hash, r.min_client_pos, r.published_at,
                    lower(hex(r.word_key)) AS word_key
             FROM games g
             LEFT JOIN releases r
               ON r.game_id = g.game_id AND r.word = g.live_word AND r.status = 'published'
             WHERE g.status = 'active'
               AND g.game_id NOT IN (SELECT game_id FROM takedowns)
             ORDER BY g.created_at DESC`,
          )
          .all()
          .map((row) => {
            // tags/platforms are JSON-encoded in the row; the wire carries real arrays.
            const typed = row as Record<string, unknown>;
            return {
              ...typed,
              tags: parseStringArrayField(typed.tags),
              platforms: parseStringArrayField(typed.platforms),
            };
          });
        return json(res, 200, { games: rows });
      }

      // 3. Manifest for a specific game — by game_id or by live word (D3:
      // the client Joins with the word it browsed, so the word resolves the
      // same record). Serves the release-record signature (hex) and the
      // asset manifest (mesh key -> CID) alongside the existing metadata.
      const manifestMatch = path.match(/^\/v1\/games\/([^/]+)\/manifest$/);
      if (method === 'GET' && manifestMatch) {
        const gameIdOrWord = safeDecodeURIComponent(manifestMatch[1]);
        if (gameIdOrWord === null) {
          return json(res, 400, { error: 'invalid_path' });
        }
        const game = db
          .prepare(
            `SELECT g.game_id, g.live_word, g.live_generation, r.manifest_cid, r.pkb_hash,
                    r.min_client_pos, lower(hex(r.word_key)) AS word_key,
                    lower(hex(r.developer_sig)) AS developer_sig, r.asset_manifest
             FROM games g
             JOIN releases r ON r.game_id = g.game_id AND r.word = g.live_word
             WHERE (g.game_id = ? OR g.live_word = ?) AND g.status = 'active'
               AND g.game_id NOT IN (SELECT game_id FROM takedowns)`,
          )
          .get(gameIdOrWord, gameIdOrWord);
        if (!game) {
          return json(res, 404, { error: 'game_not_found' });
        }
        const typed = game as Record<string, unknown>;
        let assetManifest: Record<string, string> | null = null;
        if (typeof typed.asset_manifest === 'string' && typed.asset_manifest.length > 0) {
          try {
            const parsed: unknown = JSON.parse(typed.asset_manifest);
            if (parsed && typeof parsed === 'object' && !Array.isArray(parsed)) {
              assetManifest = parsed as Record<string, string>;
            }
          } catch {
            // Stored by the publish route as canonical JSON; a parse failure
            // keeps the field null rather than serving a broken mapping.
          }
        }
        return json(res, 200, { ...typed, asset_manifest: assetManifest });
      }

      // 4. R2 Chunk PUT / GET (immutable CID store).
      // Design choice: chunks are content-addressed shared blobs (no per-owner
      // ACL table yet). If Studio adds private/unlisted builds later, add an
      // owner-tracking table before allowing cross-developer CID references.
      const chunkMatch = path.match(/^\/v1\/chunks\/([0-9a-f]{64})$/);
      if (chunkMatch) {
        const cid = chunkMatch[1];
        const chunkPath = join(cfg.r2Dir, `${cid}.chunk`);
        if (method === 'PUT') {
          const data = await readBytes(req);
          const actual = sha256Hex(data);
          if (actual !== cid) {
            return json(res, 400, { error: 'cid_mismatch', expected: cid, actual });
          }
          writeFileSync(chunkPath, data);
          return json(res, 201, { cid, size: data.length });
        }
        if (method === 'GET') {
          if (!existsSync(chunkPath)) {
            return json(res, 404, { error: 'chunk_not_found' });
          }
          const data = readFileSync(chunkPath);
          res.writeHead(200, {
            'content-type': 'application/octet-stream',
            'content-length': data.length.toString(),
            'cache-control': 'immutable, max-age=31536000',
            'x-content-type-options': 'nosniff',
          });
          res.end(data);
          return;
        }
      }

      // 5. Publish word-versioned release
      if (method === 'POST' && path === '/v1/publish') {
        const body = await readJson(req);
        const gameId = String(body.game_id ?? '').trim();
        const devId = String(body.developer_id ?? '').trim();
        const word = String(body.word ?? '').trim();
        const manifestCid = String(body.manifest_cid ?? '').trim();
        const pkbHash = String(body.pkb_hash ?? '').trim();

        if (
          !gameId ||
          gameId.length > 64 ||
          !devId ||
          devId.length > 64 ||
          !isValidWord(word) ||
          !isValidCid(manifestCid) ||
          !pkbHash ||
          pkbHash.length > 128
        ) {
          return json(res, 400, { error: 'invalid_publish_payload' });
        }

        // Display metadata is optional and validated separately, so a bad
        // field names itself instead of masquerading as a payload problem.
        const metadata = extractPublishMetadata(body);
        if (!metadata.ok) {
          return json(res, 400, { error: 'invalid_publish_metadata', field: metadata.field });
        }

        // D4: review routing. The declared signals (absent for the operator
        // CLI, which publishes tier 0) are routed exactly per the C++
        // reference — tier 0 auto-publishes, every other tier lands
        // quarantined. first_publish is derived from the registry below,
        // never declared, so a republish cannot claim first-release status.
        const declared = parseDeclaredReviewSignals(body.review_signals);
        if (!declared.ok) {
          return json(res, 400, { error: 'invalid_review_signals', field: declared.field });
        }

        // D3: the registry never lies. The bundle chunk must be stored and
        // hash-verify against manifest_cid before any registry write — a
        // publish for a CID that was never PUT (or whose stored bytes no
        // longer match) is refused with a mapped error and zero rows.
        if (!readVerifiedChunk(cfg.r2Dir, manifestCid)) {
          return json(res, 409, { error: 'chunk_not_found', manifest_cid: manifestCid });
        }

        // The asset manifest (mesh key -> CID) is optional too, and every
        // chunk it names must already be stored and hash-verified.
        const assets = extractAssetManifest(body, cfg.r2Dir);
        if (!assets.ok) {
          const status = assets.error === 'chunk_not_found' ? 409 : 400;
          return json(res, status, { error: assets.error, key: assets.key });
        }

        const existingGame = db
          .prepare('SELECT game_id, salt, live_word, live_position, live_generation FROM games WHERE game_id = ?')
          .get(gameId) as
          | { game_id: string; salt: Buffer; live_word: string | null; live_position: number; live_generation: number }
          | undefined;

        const reserved = db
          .prepare(`SELECT scope FROM word_reservations WHERE word = ? AND (scope = 'global' OR game_id = ?)`)
          .get(word, gameId) as { scope: string } | undefined;

        // 'publish' is globally reserved for first releases only.
        if (reserved && !(word === 'publish' && !existingGame)) {
          return json(res, 409, { error: 'word_reserved', word });
        }

        const salt = existingGame ? Buffer.from(existingGame.salt) : randomBytes(16);
        const nextGen = existingGame ? existingGame.live_generation + 1 : 1;
        const wordKey = computeWordKey(salt, word);

        // D4: route the submission. first_publish comes from the registry
        // state, not the wire; every non-tier-0 decision lands 'quarantined'
        // (the reference's "queue" — the one non-live state the registry
        // has), so a flagged submission never goes live.
        const review = routeSubmission({
          clean_scan: declared.declared?.clean_scan ?? true,
          uses_marketplace: declared.declared?.uses_marketplace ?? false,
          uses_exchange: declared.declared?.uses_exchange ?? false,
          stores_user_text: declared.declared?.stores_user_text ?? false,
          report_spike: declared.declared?.report_spike ?? false,
          capabilities: declared.declared?.capabilities ?? 0,
          prior_violations: declared.declared?.prior_violations ?? 0,
          first_publish: !existingGame,
        });
        const releaseStatus = releaseStatusFor(review);
        const goesLive = releaseStatus === 'published';

        // D4 (OD-5): the release-record signature is a real Ed25519 signature
        // under the release secret — independent of the ticket secret —
        // verifiable client-side against the committed trust anchor
        // (third_party/ed25519/poko_release_anchor.h). registry_sig stays an
        // HMAC under the ticket secret: it attests the registry's own write.
        const devSig = signReleaseRecord(cfg.releaseSecret ?? cfg.ticketSecret, wordKey, manifestCid);
        const regSig = createHmac('sha256', cfg.ticketSecret).update(wordKey).digest();

        db.exec('BEGIN');
        let nextPos = 0;
        try {
          // Position is assigned as max(position) + 1 across ALL releases of
          // the game — not live_position + 1 — because a quarantined release
          // now occupies a position without ever becoming live.
          const posRow = db
            .prepare('SELECT COALESCE(MAX(position), 0) + 1 AS next_pos FROM releases WHERE game_id = ?')
            .get(gameId) as { next_pos: number };
          nextPos = posRow.next_pos;

          const m = metadata.metadata;
          if (!existingGame) {
            db.prepare(
              `INSERT INTO games (game_id, developer_id, salt, live_word, live_position, live_generation, status, created_at,
                                  title, description, artwork_cid, category, tags, platforms)
               VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
            ).run(
              gameId,
              devId,
              salt,
              word,
              goesLive ? nextPos : 0, // nothing is live until the release is
              nextGen,
              goesLive ? 'active' : releaseStatus,
              nowSec,
              m.title,
              m.description,
              m.artwork_cid,
              m.category,
              m.tags,
              m.platforms,
            );
          } else if (goesLive) {
            // COALESCE keeps earlier metadata for publishes that omit it.
            db.prepare(
              `UPDATE games SET live_word = ?, live_position = ?, live_generation = ?, status = 'active',
                       title = COALESCE(?, title), description = COALESCE(?, description),
                       artwork_cid = COALESCE(?, artwork_cid), category = COALESCE(?, category),
                       tags = COALESCE(?, tags), platforms = COALESCE(?, platforms)
               WHERE game_id = ?`,
            ).run(word, nextPos, nextGen, m.title, m.description, m.artwork_cid, m.category, m.tags, m.platforms, gameId);
          } else {
            // Quarantined update: the live pointers stay on the currently
            // published release; the game itself hides from the catalog and
            // the manifest route until a tier-0 publish follows.
            db.prepare(
              `UPDATE games SET status = ?,
                       title = COALESCE(?, title), description = COALESCE(?, description),
                       artwork_cid = COALESCE(?, artwork_cid), category = COALESCE(?, category),
                       tags = COALESCE(?, tags), platforms = COALESCE(?, platforms)
               WHERE game_id = ?`,
            ).run(releaseStatus, m.title, m.description, m.artwork_cid, m.category, m.tags, m.platforms, gameId);
          }

          db.prepare(
            `INSERT INTO releases (game_id, word, word_key, position, manifest_cid, asset_url, pkb_hash, previous_word, developer_sig, registry_sig, asset_manifest, status, published_at, min_client_pos)
             VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0)`,
          ).run(
            gameId,
            word,
            wordKey,
            nextPos,
            manifestCid,
            `/v1/chunks/${manifestCid}`,
            pkbHash,
            existingGame?.live_word ?? null,
            devSig,
            regSig,
            assets.manifest === null ? null : JSON.stringify(assets.manifest),
            releaseStatus,
            nowSec,
          );
          db.exec('COMMIT');
        } catch (err) {
          db.exec('ROLLBACK');
          console.error('publish_conflict:', err);
          return json(res, 409, { error: 'publish_conflict' });
        }

        return json(res, 201, {
          game_id: gameId,
          word,
          word_key: wordKey.toString('hex'),
          position: nextPos,
          generation: nextGen,
          // D4: the release lands 'published' (tier 0) or 'quarantined'
          // (tier 1-3), with the routing decision attached.
          status: releaseStatus,
          review: { tier: review.tier, reason: review.reason },
          // The release-record signature (hex): the publishing consumer —
          // the operator CLI — verifies it over word_key + manifest_cid
          // before trusting the receipt.
          developer_sig: devSig.toString('hex'),
        });
      }

      // 6. Slot registration & heartbeat (P4 D2: real numbers on the wire)
      if (method === 'POST' && path === '/v1/slots/register') {
        const body = await readJson(req);
        const slotId = String(body.slot_id ?? '').trim();
        const gameId = String(body.game_id ?? '').trim();
        const region = String(body.region ?? 'local').trim();
        const hostAddr = String(body.host_addr ?? '127.0.0.1').trim();
        const udpPort = Number(body.udp_port ?? 7777);
        const wsPort = Number(body.ws_port ?? 7778);
        const maxCcu = Number(body.max_ccu ?? 20);
        const ccu = Number(body.ccu ?? 0);
        const state = String(body.state ?? 'ready').trim();
        if (!slotId || slotId.length > 128 || !gameId || gameId.length > 64 || region.length > 64 || hostAddr.length > 253) {
          return json(res, 400, { error: 'invalid_slot' });
        }
        // Referential integrity: a slot may only advertise a registered game.
        const gameExists = db.prepare('SELECT 1 FROM games WHERE game_id = ?').get(gameId);
        if (!gameExists) {
          return json(res, 400, { error: 'unknown_game', game_id: gameId });
        }
        // The control-plane contract is the mirror's ready/draining/dead;
        // cold/waking are host-internal and must not cross the wire.
        if (!SLOT_STATES.includes(state as (typeof SLOT_STATES)[number])) {
          return json(res, 400, { error: 'invalid_slot_state', state });
        }
        if (!Number.isInteger(udpPort) || udpPort < 1 || udpPort > 65535 || !Number.isInteger(wsPort) || wsPort < 1 || wsPort > 65535) {
          return json(res, 400, { error: 'invalid_slot_port' });
        }
        if (!Number.isInteger(maxCcu) || maxCcu < 1 || maxCcu > 1000) {
          return json(res, 400, { error: 'invalid_slot_max_ccu' });
        }
        if (!Number.isInteger(ccu) || ccu < 0 || ccu > maxCcu) {
          return json(res, 400, { error: 'invalid_slot_ccu', ccu });
        }
        // The upsert stays keyed on slot_id alone; cross-host slot-id
        // uniqueness is the host PR's job (it derives one per process).
        db.prepare(
          `INSERT INTO slot_registry (slot_id, game_id, region, host_addr, udp_port, ws_port, ccu, max_ccu, state, heartbeat_at)
           VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
           ON CONFLICT(slot_id) DO UPDATE SET
             host_addr = excluded.host_addr,
             udp_port = excluded.udp_port,
             ws_port = excluded.ws_port,
             ccu = excluded.ccu,
             state = excluded.state,
             heartbeat_at = excluded.heartbeat_at`,
        ).run(slotId, gameId, region, hostAddr, udpPort, wsPort, ccu, maxCcu, state, nowSec);
        return json(res, 200, { slot_id: slotId, state, ccu });
      }

      // 7. Presence push + query (OD-4 P3 D2). POST is a service-token write
      // (the host's pusher); GET is service-token too — the portal's friend
      // forward is the only consumer (P6 D5, wave row 8: a direct player
      // token could enumerate arbitrary usernames' presence, and the caller's
      // Firebase uid lives in a different id space than presence's usernames,
      // so scoping could not be computed — the route is service-only).
      if (method === 'POST' && path === '/v1/presence') {
        const body = await readJson(req);
        const userId = String(body.user_id ?? '').trim();
        const state = String(body.state ?? '').trim();
        if (!userId || (state !== 'online' && state !== 'in-game')) {
          return json(res, 400, { error: 'invalid_presence' });
        }
        const gameId = state === 'in-game' ? String(body.game_id ?? '').trim() || null : null;
        presence.upsert(userId, state, gameId);
        return json(res, 200, { user_id: userId, state, game_id: gameId, last_seen: nowSec });
      }

      if (method === 'GET' && path === '/v1/presence') {
        const requested = (url.searchParams.get('users') ?? '')
          .split(',')
          .map((u) => u.trim())
          .filter(Boolean)
          .slice(0, 200);
        return json(res, 200, presence.get(requested));
      }

      // 8. Matchmake -> 30-second HMAC ticket
      if (method === 'POST' && path === '/v1/matchmake') {
        const body = await readJson(req);
        const gameId = String(body.game_id ?? '').trim();
        const wordKey = String(body.word_key ?? '').trim();
        if (!gameId || !wordKey) {
          return json(res, 400, { error: 'missing_game_or_word_key' });
        }
        // Heartbeat expiry is enforced by the SELECT's TTL filter itself
        // (D1, OD-5): anything that has not beaten its heart within 60 s is
        // unselectable here even while still marked ready — the periodic
        // dead-slot sweeper is the one that flips stale rows to 'dead' for
        // other readers. Matchmake performs no writes on the 503 path.
        const slot = db
          .prepare(
            `SELECT slot_id, host_addr, udp_port, ws_port
             FROM slot_registry
             WHERE game_id = ? AND state = 'ready' AND ccu < max_ccu AND (? - heartbeat_at) <= 60
             ORDER BY ccu ASC LIMIT 1`,
          )
          .get(gameId, nowSec) as
          | { slot_id: string; host_addr: string; udp_port: number; ws_port: number }
          | undefined;

        if (!slot) {
          // No queue exists behind this 503; the old queued:true placeholder
          // promised one that does not, so it is gone.
          return json(res, 503, { error: 'no_ready_slot' });
        }

        const sessionId = `sess_${randomBytes(6).toString('hex')}`;
        const issuedAt = nowSec;
        const expiresAt = nowSec + 30;
        const mac = signLaunchTicket(
          {
            session_id: sessionId,
            slot_id: slot.slot_id,
            game_id: gameId,
            word_key: wordKey,
            issued_at: issuedAt,
            expires_at: expiresAt,
          },
          cfg.ticketSecret,
        );
        return json(res, 200, {
          session_id: sessionId,
          slot_id: slot.slot_id,
          game_id: gameId,
          word_key: wordKey,
          host_addr: slot.host_addr,
          udp_port: slot.udp_port,
          ws_port: slot.ws_port,
          issued_at: issuedAt,
          expires_at: expiresAt,
          mac,
        });
      }

      // 8b. Launch-ticket handle store + exchange (P4 D3). The portal mints
      // the handle, matchmakes the clicked game with its service token, and
      // stores the ticket here; the client exchanges the handle — carried
      // opaquely on the pokox:// deep link — for the ticket after sign-in.
      if (method === 'POST' && path === '/v1/tickets/store') {
        const body = await readJson(req);
        const handle = String(body.handle ?? '').trim();
        const word = String(body.word ?? '').trim();
        const portalUid = String(body.portal_uid ?? '').trim();
        if (!isValidHandle(handle) || !isValidWord(word) || !portalUid || portalUid.length > 128) {
          return json(res, 400, { error: 'invalid_ticket_store' });
        }
        const ticket: unknown = body.ticket;
        if (!isStoredLaunchTicket(ticket)) {
          return json(res, 400, { error: 'invalid_ticket_store' });
        }
        const expectedMac = signLaunchTicket(ticket, cfg.ticketSecret);
        const presentedBuf = Buffer.from(ticket.mac, 'utf8');
        const expectedBuf = Buffer.from(expectedMac, 'utf8');
        if (presentedBuf.length !== expectedBuf.length || !timingSafeEqual(presentedBuf, expectedBuf)) {
          return json(res, 403, { error: 'invalid_ticket_mac' });
        }
        ticketHandles.upsert(handle, word, portalUid, ticket);
        return json(res, 201, { ok: true });
      }

      if (method === 'POST' && path === '/v1/tickets/exchange') {
        const body = await readJson(req);
        const handle = String(body.handle ?? '').trim();
        const word = String(body.word ?? '').trim();
        if (!isValidHandle(handle) || !isValidWord(word)) {
          return json(res, 400, { error: 'invalid_exchange_request' });
        }
        const claims = firebaseClaims;
        if (!claims) {
          // Fail-closed backstop; the seam guard has already answered 401.
          return json(res, 401, { error: 'unauthorized' });
        }
        const entry = ticketHandles.consume(handle);
        if (!entry) {
          // Used, expired, or never minted: the same honest 410, single-use by construction.
          return json(res, 410, { error: 'handle_expired_or_used' });
        }
        if (claims.sub !== entry.portal_uid) {
          return json(res, 403, { error: 'uid_mismatch' });
        }
        if (word !== entry.word) {
          return json(res, 403, { error: 'word_mismatch' });
        }
        return json(res, 200, entry.ticket);
      }

      // 9. Economy double-entry ledger commit + wallet read
      //
      // P6 D3 (P0-4): the trust assumption, explicit — a valid service token
      // IS the authorization to name accounts and move Pokoins here; this
      // route exists for trusted callers (the host's play-payout path, the
      // portal's ledger adapter). Service trust decides WHO may call; the
      // gates below decide WHAT the economy allows: the same velocity and
      // P2P rules the player-facing routes run through preflightTrade,
      // enforced against the ledger itself. Gated, not deleted (locked
      // decision).
      if (method === 'POST' && path === '/v1/internal/commit') {
        const body = await readJson(req);
        const from = String(body.from_account ?? '').trim();
        const to = String(body.to_account ?? '').trim();
        const amount = Number(body.amount ?? 0);
        const reason = String(body.reason ?? 'play_payout').trim();
        const idemKey = String(body.idem_key ?? '').trim();

        if (!from || !to || from === to || !Number.isInteger(amount) || amount <= 0 || !idemKey) {
          return json(res, 400, { error: 'invalid_ledger_commit' });
        }
        // P6 D3 (P0-4): bounded metadata — an unbounded reason or idem key
        // is a junk-row and log-injection lever on a trusted route.
        if (reason.length > 128 || idemKey.length > 128) {
          return json(res, 400, { error: 'invalid_ledger_commit', field: reason.length > 128 ? 'reason' : 'idem_key' });
        }

        // The same currency rules the player-facing routes run: a player→
        // player move is a P2P transfer (blocked — Pokoins move only through
        // the gated surfaces), and the paying account rides the daily
        // velocity limit. Counted from the ledger itself, so the rule cannot
        // drift from what actually posted.
        const isP2pTransfer = from.startsWith('u_') && to.startsWith('u_');
        const dayStart = nowSec - (nowSec % 86400);
        const velocityRow = db
          .prepare(
            'SELECT COUNT(DISTINCT tx_id) AS n FROM local_ledger WHERE account_id = ? AND created_at >= ?',
          )
          .get(from, dayStart) as { n: number };
        const currencyReason = canExecutePokoinsTx({
          isP2pTransfer,
          userTxCountToday: Number(velocityRow.n),
        });
        if (currencyReason) {
          return json(res, 403, { error: currencyReason });
        }

        const existing = db
          .prepare('SELECT tx_id FROM local_ledger WHERE idem_key = ? LIMIT 1')
          .get(idemKey) as { tx_id: string } | undefined;
        if (existing) {
          return json(res, 200, { tx_id: existing.tx_id, idempotent_replay: true });
        }

        const txId = `tx_${randomBytes(6).toString('hex')}`;
        db.exec('BEGIN');
        try {
          const ins = db.prepare(
            `INSERT INTO local_ledger (tx_id, account_id, delta_pokoins, reason, idem_key, created_at)
             VALUES (?, ?, ?, ?, ?, ?)`,
          );
          ins.run(txId, from, -amount, reason, idemKey, nowSec);
          ins.run(txId, to, amount, reason, idemKey, nowSec);
          db.exec('COMMIT');
        } catch (err) {
          db.exec('ROLLBACK');
          console.error('ledger_commit_failed:', err);
          return json(res, 409, { error: 'ledger_commit_failed' });
        }
        return json(res, 201, { tx_id: txId, amount });
      }

      const walletMatch = path.match(/^\/v1\/wallet\/([^/]+)$/);
      if (method === 'GET' && walletMatch) {
        // P6 D3 (P0-3): owner-only for player credentials. Any signed-in
        // player used to be able to read any account's balance; the path
        // must name the caller's own subject (or the account id minted from
        // it). The guard's service-token override — the portal's trusted
        // forward — remains the one cross-account path.
        const userId = safeDecodeURIComponent(walletMatch[1]);
        if (userId === null) {
          return json(res, 400, { error: 'invalid_path' });
        }
        const isServiceCaller = guard.isService;
        if (!isServiceCaller) {
          const claims = firebaseClaims;
          if (!claims) {
            // Fail-closed backstop; the seam guard has already answered 401.
            return json(res, 401, { error: 'unauthorized' });
          }
          if (!walletOwnerMatch(userId, claims.sub)) {
            return json(res, 403, { error: 'wallet_owner_mismatch' });
          }
        }
        if (cfg.playerSource) {
          try {
            const wallet = await cfg.playerSource.getWallet(userId);
            return json(res, 200, {
              user_id: userId,
              balance_pokoins: wallet.balance,
              transactions: wallet.transactions,
            });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const row = db
          .prepare('SELECT COALESCE(SUM(delta_pokoins), 0) AS balance FROM local_ledger WHERE account_id = ?')
          .get(userId) as { balance: number };
        const txRows = db
          .prepare(
            `SELECT id, delta_pokoins, reason, created_at
             FROM local_ledger
             WHERE account_id = ?
             ORDER BY id DESC
             LIMIT 50`,
          )
          .all(userId) as Array<{ id: number; delta_pokoins: number; reason: string; created_at: number }>;
        return json(res, 200, {
          user_id: userId,
          balance_pokoins: row.balance,
          transactions: txRows.map((tx) => ({
            id: String(tx.id),
            delta: tx.delta_pokoins,
            reason: tx.reason,
            at: new Date(tx.created_at * 1000).toISOString(),
          })),
        });
      }

      // 10. Takedown (D4): the operator's removal write. The terminal
      // takedowns row, the game's status flip and its release_audit append
      // commit in one transaction — a removal never lands without its audit
      // row, and the audit row never lands without the removal. Catalog and
      // manifest exclusion already read from this state.
      const takedownMatch = path.match(/^\/v1\/games\/([^/]+)\/takedown$/);
      if (method === 'POST' && takedownMatch) {
        const body = await readJson(req);
        const reason = String(body.reason ?? '').trim();
        // Machine reason codes only — the takedowns CHECK vocabulary (d1
        // migration 0003, takedown_gate.py's reason map plus the operator
        // reasons). A free-text-only reason is refused here, never stored.
        if (!(TAKEDOWN_REASONS as readonly string[]).includes(reason)) {
          return json(res, 400, { error: 'unsupported_reason', reason, allowed: TAKEDOWN_REASONS });
        }
        const gameIdOrWord = safeDecodeURIComponent(takedownMatch[1]);
        if (gameIdOrWord === null) {
          return json(res, 400, { error: 'invalid_path' });
        }
        const game = db
          .prepare('SELECT game_id, live_word, status FROM games WHERE game_id = ? OR live_word = ?')
          .get(gameIdOrWord, gameIdOrWord) as { game_id: string; live_word: string | null; status: string } | undefined;
        if (!game) {
          return json(res, 404, { error: 'game_not_found' });
        }
        if (game.status === 'taken_down' || db.prepare('SELECT 1 FROM takedowns WHERE game_id = ?').get(game.game_id)) {
          // Terminal in v1 (MOD-08 reinstatement is the appeal flow's job).
          return json(res, 409, { error: 'already_taken_down' });
        }
        const detail = typeof body.detail === 'string' && body.detail.trim().length > 0 ? body.detail.trim().slice(0, 1000) : `operator takedown (${reason})`;
        const liveWord = game.live_word ?? '';

        db.exec('BEGIN');
        try {
          db.prepare(
            `INSERT INTO takedowns (game_id, reason, detail, actor_id, taken_down_at, live_word, refund_basis_points)
             VALUES (?, ?, ?, 'operator', ?, ?, ?)`,
          ).run(game.game_id, reason, detail, nowSec, liveWord, TAKEDOWN_REFUND_BASIS_POINTS);
          db.prepare(`UPDATE games SET status = 'taken_down' WHERE game_id = ?`).run(game.game_id);
          db.prepare(
            `INSERT INTO release_audit (game_id, action, from_word, to_word, actor_id, reason, at)
             VALUES (?, 'takedown', ?, '', 'operator', ?, ?)`,
          ).run(game.game_id, liveWord, reason, nowSec);
          db.exec('COMMIT');
        } catch (err) {
          db.exec('ROLLBACK');
          console.error('takedown_conflict:', err);
          return json(res, 409, { error: 'takedown_conflict' });
        }
        return json(res, 200, {
          game_id: game.game_id,
          word: liveWord,
          reason,
          refund_basis_points: TAKEDOWN_REFUND_BASIS_POINTS,
          taken_down_at: nowSec,
        });
      }

      // 11. Ops read path (D4): the review "console" for P5 scale — raw
      // JSON, service token, newest-first. Reads the moderation stores via
      // the configured source; without one this answers 503 fail-closed
      // rather than serving a fake empty queue.
      // Shared player routes (Web, Client, and Studio) backed by playerSource.
      // Fail-closed with 503 when POKOX_PG_URI is unconfigured.
      if (
        (method === 'GET' || method === 'POST') && path === '/v1/player/favorites'
      ) {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromHeader = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromHeader : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const favorites = await cfg.playerSource.getFavorites(username);
            return json(res, 200, { favorites });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const body = await readJson(req);
        const word = String(body.word ?? '').trim().toLowerCase();
        if (!/^[a-z0-9][a-z0-9_-]{0,47}$/i.test(word)) {
          return json(res, 400, { error: 'invalid_word' });
        }
        const action = body.action === 'add' ? 'add' : body.action === 'remove' ? 'remove' : undefined;
        try {
          const result = await cfg.playerSource.setFavorite(username, word, action);
          return json(res, 200, result);
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if ((method === 'GET' || method === 'POST' || method === 'PATCH') && path === '/v1/player/messages') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromHeader = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromHeader : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const [messages, unreadCount] = await Promise.all([
              cfg.playerSource.listMessages(username),
              cfg.playerSource.countUnreadMessages(username),
            ]);
            return json(res, 200, { messages, unreadCount });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const body = await readJson(req);
        if (method === 'POST') {
          const to = String(body.to ?? '').trim();
          const text = String(body.body ?? '').trim();
          if (!/^[a-z0-9_.-]{2,32}$/i.test(to)) {
            return json(res, 400, { error: 'invalid_recipient' });
          }
          if (to.toLowerCase() === username.toLowerCase()) {
            return json(res, 400, { error: 'self_message_forbidden' });
          }
          if (text.length < 1 || text.length > 400) {
            return json(res, 400, { error: 'invalid_message_length' });
          }
          try {
            const message = await cfg.playerSource.sendMessage(username, to, text);
            const unreadCount = await cfg.playerSource.countUnreadMessages(username);
            return json(res, 201, { sent: true, message, unreadCount });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const peer = String(body.with ?? '').trim();
        if (!peer || peer.length > 64) {
          return json(res, 400, { error: 'invalid_peer' });
        }
        try {
          const updated = await cfg.playerSource.markThreadRead(username, peer);
          const unreadCount = await cfg.playerSource.countUnreadMessages(username);
          return json(res, 200, { updated, unreadCount });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if ((method === 'GET' || method === 'POST') && path === '/v1/communities') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        if (method === 'GET') {
          try {
            const viewer = url.searchParams.get('viewer')?.trim() || null;
            const communities = await cfg.playerSource.listCommunities(viewer);
            return json(res, 200, { communities });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const isServiceCaller = guard.isService;
        const userFromHeader = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromHeader : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        const body = await readJson(req);
        if (body.action === 'create') {
          const name = String(body.name ?? '').trim();
          const description = String(body.description ?? '').trim().slice(0, 200);
          if (name.length < 3 || name.length > 50) {
            return json(res, 400, { error: 'invalid_name' });
          }
          const iconUrl = typeof body.iconUrl === 'string' && /^data:image\/(png|jpeg|webp);base64,/i.test(body.iconUrl) && body.iconUrl.length <= 750_000
            ? body.iconUrl
            : undefined;
          try {
            const communities = await cfg.playerSource.createCommunity(username, name, description, iconUrl);
            return json(res, 201, { ok: true, communities });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        if (body.action === 'join' || body.action === 'leave') {
          const id = String(body.id ?? '').trim();
          if (!id || id.length > 64) {
            return json(res, 400, { error: 'invalid_community_id' });
          }
          try {
            const communities = await cfg.playerSource.setCommunityMembership(
              username,
              id,
              body.action === 'join',
            );
            return json(res, 200, { ok: true, communities });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        return json(res, 400, { error: 'invalid_action' });
      }

      if ((method === 'GET' || method === 'POST') && path === '/v1/player/social') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromQuery = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromQuery : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        const withBadges = <T extends { username: string }>(rows: T[]) =>
          rows.map((row) => ({
            ...row,
            badges: resolveOfficialBadges({
              username: row.username,
              isInCreatorsGroup: false,
              totalGameVisits: 0,
            }),
          }));
        const socialSnapshot = async () => {
          const [friends, requests] = await Promise.all([
            cfg.playerSource!.listFriends(username),
            cfg.playerSource!.listFriendRequests(username),
          ]);
          return {
            friends: withBadges(friends),
            incomingRequests: withBadges(requests.incoming),
            outgoingRequests: withBadges(requests.outgoing),
          };
        };

        if (method === 'GET') {
          try {
            const payload = await socialSnapshot();
            const q = url.searchParams.get('q');
            if (q !== null) {
              const results = await cfg.playerSource.searchPlayers(username, q);
              return json(res, 200, { ...payload, results: withBadges(results) });
            }
            return json(res, 200, payload);
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }

        const body = await readJson(req);
        const action = typeof body.action === 'string' ? body.action.trim() : '';
        const target = typeof body.username === 'string' ? body.username.trim() : '';
        if (target.length < 3 || target.length > 32) {
          return json(res, 400, { error: 'Username must be 3–32 characters.' });
        }
        try {
          let status: string | undefined;
          if (action === 'add' || action === 'request') {
            const result = await cfg.playerSource.addFriendRequest(username, target);
            status = result;
            if (result === 'self') return json(res, 400, { error: 'Cannot add yourself.' });
            if (result === 'not_found') {
              return json(res, 404, { error: `No player found with username "${target}".` });
            }
            if (result === 'limit') {
              return json(res, 409, { error: 'Friend limit reached (50 max).' });
            }
          } else if (action === 'accept') {
            status = (await cfg.playerSource.acceptFriendRequest(username, target)) ? 'accepted' : 'not_found';
          } else if (action === 'decline') {
            status = (await cfg.playerSource.declineFriendRequest(username, target)) ? 'declined' : 'not_found';
          } else if (action === 'cancel') {
            status = (await cfg.playerSource.cancelFriendRequest(username, target)) ? 'cancelled' : 'not_found';
          } else if (action === 'remove') {
            await cfg.playerSource.removeFriend(username, target);
            status = 'removed';
          } else {
            return json(res, 400, { error: 'Invalid action.' });
          }
          const payload = await socialSnapshot();
          return json(res, 200, { ...payload, status });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if (method === 'GET' && path === '/v1/player/badges') {
        const target = (url.searchParams.get('username') ?? '').trim();
        if (!target) return json(res, 400, { error: 'missing_username' });
        const primaryBadges = resolveOfficialBadges({
          username: target,
          isInCreatorsGroup: false,
          totalGameVisits: 0,
        });
        return json(res, 200, { username: target, primaryBadges });
      }

      if ((method === 'GET' || method === 'POST') && path === '/v1/player/preferences') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromQuery = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromQuery : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const preferences = await cfg.playerSource.getPreferences(username);
            return json(res, 200, { preferences });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const body = await readJson(req);
        try {
          const preferences = await cfg.playerSource.setPreferences(username, body);
          return json(res, 200, { saved: true, preferences });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if ((method === 'GET' || method === 'POST') && path === '/v1/player/tickets') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromHeader = url.searchParams.get('user')?.trim() ?? '';
        const username = isServiceCaller ? userFromHeader : firebaseClaims?.sub ?? '';
        if (!username) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const tickets = await cfg.playerSource.listTickets(username);
            return json(res, 200, { tickets });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const body = await readJson(req);
        const subject = String(body.subject ?? '').trim();
        const category = String(body.category ?? '').trim().toLowerCase();
        const message = String(body.message ?? '').trim();
        const contactEmail = typeof body.contactEmail === 'string' ? body.contactEmail.trim() : '';
        const priority = String(body.priority ?? 'normal').trim().toLowerCase();
        const platform = String(body.platform ?? 'web').trim().toLowerCase();
        const referenceUrl = typeof body.referenceUrl === 'string' ? body.referenceUrl.trim() : '';
        const screenshotDataUrl = typeof body.screenshotDataUrl === 'string' ? body.screenshotDataUrl.trim() : '';
        const validCats = new Set(['account', 'safety', 'bug', 'publishing', 'billing']);
        const validPriorities = new Set(['low', 'normal', 'high', 'urgent']);
        const validPlatforms = new Set(['web', 'windows', 'macos', 'linux', 'studio']);
        if (subject.length < 3 || subject.length > 100) {
          return json(res, 400, { error: 'invalid_subject' });
        }
        if (!validCats.has(category)) {
          return json(res, 400, { error: 'invalid_category' });
        }
        if (message.length < 10 || message.length > 2000) {
          return json(res, 400, { error: 'invalid_message' });
        }
        if (contactEmail && (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(contactEmail) || contactEmail.length > 254)) {
          return json(res, 400, { error: 'invalid_email' });
        }
        if (!validPriorities.has(priority)) {
          return json(res, 400, { error: 'invalid_priority' });
        }
        if (!validPlatforms.has(platform)) {
          return json(res, 400, { error: 'invalid_platform' });
        }
        if (referenceUrl && (!/^https?:\/\//i.test(referenceUrl) || referenceUrl.length > 300)) {
          return json(res, 400, { error: 'invalid_reference_url' });
        }
        if (
          screenshotDataUrl &&
          (!/^data:image\/(png|jpeg|webp);base64,/i.test(screenshotDataUrl) || screenshotDataUrl.length > 750_000)
        ) {
          return json(res, 400, { error: 'invalid_screenshot' });
        }
        try {
          const result = await cfg.playerSource.createTicket({
            username,
            subject,
            category,
            message,
            contactEmail: contactEmail || undefined,
            priority,
            platform,
            referenceUrl: referenceUrl || undefined,
            screenshotDataUrl: screenshotDataUrl || undefined,
          });
          return json(res, 201, { created: true, ...result });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if ((method === 'GET' || method === 'POST' || method === 'PATCH' || method === 'DELETE') && path === '/v1/studio/experiences') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromQuery = url.searchParams.get('user')?.trim() ?? '';
        const owner = isServiceCaller ? userFromQuery : firebaseClaims?.sub ?? '';
        if (!owner) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const experiences = await cfg.playerSource.listExperiences(owner);
            return json(res, 200, { experiences });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        if (method === 'POST') {
          const body = await readJson(req);
          const name = String(body.name ?? '').trim();
          const genre = String(body.genre ?? 'Adventure').trim().slice(0, 40) || 'Adventure';
          const visibility = body.visibility === 'public' ? 'public' : 'private';
          const description = String(body.description ?? '').trim().slice(0, 300);
          if (name.length < 3 || name.length > 50) {
            return json(res, 400, { error: 'invalid_name' });
          }
          try {
            const result = await cfg.playerSource.createExperience({
              owner,
              name,
              genre,
              visibility,
              description,
            });
            return json(res, 201, { created: true, ...result });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        if (method === 'PATCH') {
          const body = await readJson(req);
          const id = String(body.id ?? '').trim();
          const visibility = body.visibility === 'public' ? 'public' : 'private';
          if (!id) return json(res, 400, { error: 'invalid_id' });
          try {
            const experiences = await cfg.playerSource.setExperienceVisibility(owner, id, visibility);
            return json(res, 200, { experiences });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const id = (url.searchParams.get('id') ?? '').trim();
        if (!id) return json(res, 400, { error: 'invalid_id' });
        try {
          const experiences = await cfg.playerSource.deleteExperience(owner, id);
          return json(res, 200, { experiences });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if ((method === 'GET' || method === 'POST' || method === 'DELETE') && path === '/v1/studio/keys') {
        if (!cfg.playerSource) {
          return json(res, 503, { error: 'player_store_unavailable' });
        }
        const isServiceCaller = guard.isService;
        const userFromHeader = url.searchParams.get('user')?.trim() ?? '';
        const ownerUid = isServiceCaller ? userFromHeader : firebaseClaims?.sub ?? '';
        if (!ownerUid) {
          return json(res, 400, { error: 'missing_user' });
        }
        if (method === 'GET') {
          try {
            const keys = await cfg.playerSource.listStudioKeys(ownerUid);
            return json(res, 200, { keys });
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        if (method === 'POST') {
          const body = await readJson(req);
          const label = String(body.label ?? '').trim();
          if (label.length < 2 || label.length > 80) {
            return json(res, 400, { error: 'invalid_label' });
          }
          const allowedScopes = new Set([
            'games:read',
            'releases:read',
            'releases:publish',
            'analytics:read',
            'revenue:read',
            'webhooks:manage',
          ]);
          const scopes = Array.isArray(body.scopes)
            ? [...new Set(body.scopes.filter((s): s is string => typeof s === 'string' && allowedScopes.has(s)))]
            : ['games:read'];
          try {
            const result = await cfg.playerSource.createStudioKey(
              ownerUid,
              label,
              scopes.length > 0 ? scopes : ['games:read'],
            );
            return json(res, 201, result);
          } catch {
            return json(res, 502, { error: 'player_store_failed' });
          }
        }
        const id = (url.searchParams.get('id') ?? '').slice(0, 32);
        if (!id) {
          return json(res, 400, { error: 'invalid_key_id' });
        }
        try {
          const keys = await cfg.playerSource.revokeStudioKey(ownerUid, id);
          return json(res, 200, { keys });
        } catch {
          return json(res, 502, { error: 'player_store_failed' });
        }
      }

      if (method === 'GET' && (path === '/v1/moderation/events' || path === '/v1/moderation/cases')) {
        if (!cfg.moderationSource) {
          return json(res, 503, { error: 'moderation_store_unavailable' });
        }
        const limitRaw = Number(url.searchParams.get('limit') ?? '50');
        const limit = Number.isInteger(limitRaw) ? Math.min(200, Math.max(1, limitRaw)) : 50;
        try {
          const rows =
            path === '/v1/moderation/events'
              ? { events: await cfg.moderationSource.listEvents(limit) }
              : { cases: await cfg.moderationSource.listCases(limit) };
          return json(res, 200, rows);
        } catch {
          return json(res, 502, { error: 'moderation_store_read_failed' });
        }
      }

      // 12. Exchange (OD-4 P5 D2) — shares trading live behind 18+ step-up.
      // The public book read; mutating routes below. Without Postgres wiring
      // every exchange route answers 503 (fail closed).
      const exchangeBookMatch = path.match(/^\/v1\/exchange\/book\/([^/]+)$/);
      if (method === 'GET' && exchangeBookMatch) {
        const store = requireExchange();
        if (!store) return json(res, 503, { error: 'exchange_unavailable' });
        const word = safeDecodeURIComponent(exchangeBookMatch[1]);
        if (word === null) {
          return json(res, 400, { error: 'invalid_path' });
        }
        const book = await store.book(word);
        if (!book.ok) return json(res, EXCHANGE_ERROR_STATUS[book.error], { error: book.error });
        return json(res, 200, {
          game: word,
          listings: book.value.map((l) => ({
            listing_id: l.listingId,
            game: l.game,
            seller: l.seller,
            shares: l.shares,
            price_per_share: l.pricePerShare,
            status: l.status,
          })),
        });
      }

      if (
        method === 'POST' &&
        (path === '/v1/exchange/list' || path === '/v1/exchange/fill' || path === '/v1/exchange/cancel')
      ) {
        const body = await readJson(req);
        // P6 D5 (P2-5): the fill's order id becomes the ledger's idem key —
        // an unbounded string is junk-key bloat on a money path. Checked
        // before the store wiring (or its fail-closed 503) so the cap binds
        // on every deployment.
        if (path === '/v1/exchange/fill' && String(body.order_id ?? '').trim().length > 64) {
          return json(res, 400, { error: 'invalid_order' });
        }
        const store = requireExchange();
        if (!store) return json(res, 503, { error: 'exchange_unavailable' });
        const claims = firebaseClaims;
        if (!claims) {
          // Fail-closed backstop; the seam guard has already answered 401.
          return json(res, 401, { error: 'unauthorized' });
        }
        // The ordered gate (spec D2): verified claim (the guard) -> 18+ via
        // user_legal_state -> G5 device step-up -> velocity. Every refusal
        // here precedes any write: the gate is read-only by construction, so
        // a refused caller costs zero ledger rows (the PR #28 pattern).
        const gate = await store.preflightTrade({
          firebaseSub: claims.sub,
          deviceFingerprint: deviceFingerprintOf(req),
        });
        if (!gate.ok) {
          return json(res, EXCHANGE_ERROR_STATUS[gate.error], { error: gate.error });
        }

        if (path === '/v1/exchange/list') {
          const game = String(body.game ?? '').trim();
          const count = Number(body.count ?? 0);
          const pricePerShare = Number(body.price_per_share ?? 0);
          const result = await store.list({ account: gate.value, gameSlug: game, count, pricePerShare });
          if (!result.ok) return json(res, EXCHANGE_ERROR_STATUS[result.error], { error: result.error });
          const l = result.value.listing;
          return json(res, 201, {
            listing_id: l.listingId,
            game: l.game,
            seller: l.seller,
            shares: l.shares,
            price_per_share: l.pricePerShare,
            status: l.status,
          });
        }

        if (path === '/v1/exchange/fill') {
          const listingId = Number(body.listing_id ?? NaN);
          const orderId = String(body.order_id ?? '').trim();
          const result = await store.fill({ account: gate.value, listingId, orderId });
          if (!result.ok) return json(res, EXCHANGE_ERROR_STATUS[result.error], { error: result.error });
          const f = result.value;
          return json(res, 200, {
            listing_id: f.listingId,
            order_id: f.orderId,
            tx_id: f.txId,
            shares: f.shares,
            gross: f.gross,
            net: f.net,
            tax: f.tax,
            ...(f.fraudCaseId !== undefined ? { fraud_case_id: f.fraudCaseId } : {}),
            ...(f.idempotentReplay ? { idempotent_replay: true } : {}),
          });
        }

        // cancel
        const listingId = Number(body.listing_id ?? NaN);
        const result = await store.cancel({ account: gate.value, listingId });
        if (!result.ok) return json(res, EXCHANGE_ERROR_STATUS[result.error], { error: result.error });
        return json(res, 200, { listing_id: result.value.listingId, status: result.value.status });
      }

      // The freeze overturn: an operator action holding the service token
      // (the moderation console is deliberately not built in P5; this route
      // is the single honest lever a human has on a fraud case).
      if (method === 'POST' && path === '/v1/exchange/unfreeze') {
        const store = requireExchange();
        if (!store) return json(res, 503, { error: 'exchange_unavailable' });
        const body = await readJson(req);
        const caseId = Number(body.case_id ?? NaN);
        const result = await store.unfreeze({ caseId, actor: 'operator:service-token' });
        if (!result.ok) return json(res, EXCHANGE_ERROR_STATUS[result.error], { error: result.error });
        return json(res, 200, {
          case_id: result.value.caseId,
          reversed_tx_ids: result.value.reversedTxIds,
          reopened_listings: result.value.reopenedListingIds,
        });
      }

      return json(res, 404, { error: 'not_found' });
    } catch (err) {
      // D1-f: redacted — the old `detail: String(err)` leaked internals.
      // The error still lands in the server log where ops can see it.
      console.error('control-plane route error:', err);
      // P6 D5 (P2-2): body-hygiene errors map to their honest statuses — a
      // caller that sent too many bytes gets 413 and one that sent junk
      // gets 400; neither is an internal error. Everything else stays 500.
      if (err instanceof Error && err.message === 'payload_too_large') {
        return json(res, 413, { error: 'payload_too_large' });
      }
      if (err instanceof Error && (err.message === 'expected_json_object' || err.name === 'SyntaxError')) {
        return json(res, 400, { error: 'invalid_json' });
      }
      return json(res, 500, { error: 'internal_error' });
    }
  });

  server.headersTimeout = 10_000;
  server.requestTimeout = 30_000;

  server.on('close', () => {
    clearInterval(deadSlotSweeper);
    try {
      db.close();
    } catch {
      // already closed
    }
  });

  return { server, db };
}

const isEntrypoint = process.argv[1] && resolve(process.argv[1]) === resolve(import.meta.filename);

/** D4: resolve the ops read source from the environment; null keeps the routes fail-closed. */
function createModerationSourceFromEnv(): ModerationSource | undefined {
  const uri = (process.env.POKOX_MODERATION_PG_URI ?? process.env.POKOX_PG_URI ?? '').trim();
  return uri.length > 0 ? createPgModerationSource(uri) : undefined;
}

function createPlayerSourceFromEnv(): PlayerSource | undefined {
  const uri = (process.env.POKOX_PG_URI ?? '').trim();
  return uri.length > 0 ? createPgPlayerSource(uri) : undefined;
}

function loadControlEnvFile(filePath: string): number {
  if (!existsSync(filePath)) return 0;
  let loaded = 0;
  for (const rawLine of readFileSync(filePath, 'utf8').split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith('#')) continue;
    const eq = line.indexOf('=');
    if (eq <= 0) continue;
    const key = line.slice(0, eq).trim();
    if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(key)) continue;
    if (process.env[key] !== undefined && process.env[key] !== '') continue;
    let val = line.slice(eq + 1).trim();
    if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith("'") && val.endsWith("'"))) {
      val = val.slice(1, -1);
    }
    process.env[key] = val;
    loaded++;
  }
  if (!process.env.POKOX_PG_URI) {
    process.env.POKOX_PG_URI =
      process.env.AIVEN_1_PG_URI ||
      process.env.AIVEN_2_PG_URI ||
      process.env.AIVEN_3_PG_URI ||
      process.env.LAYERBASE_PG_URI ||
      process.env.YUGABYTE_PG_URI ||
      process.env.TIDB_PG_URI ||
      '';
  }
  if (!process.env.POKOX_VALKEY_URI) {
    process.env.POKOX_VALKEY_URI =
      process.env.AIVEN_1_VALKEY_URI ||
      process.env.AIVEN_2_VALKEY_URI ||
      process.env.AIVEN_3_VALKEY_URI ||
      process.env.UPSTASH_REDIS_URL ||
      '';
  }
  return loaded;
}

if (isEntrypoint) {
  const explicitEnvFile = process.env.POKOX_ENV_FILE?.trim();
  if (explicitEnvFile || process.env.POKOX_AUTOLOAD_ENV === '1') {
    const envFile = explicitEnvFile || join(process.cwd(), '.env.control');
    const loadedEnvKeys = loadControlEnvFile(envFile);
    if (loadedEnvKeys > 0) {
      console.log(`Loaded ${loadedEnvKeys} env keys from ${envFile}`);
    }
  }
  const port = Number(process.env.PORT ?? 8787);
  const dataDir = process.env.POKO_DATA_DIR ?? join(process.cwd(), '.poko-local-backend');
  mkdirSync(dataDir, { recursive: true });
  const d1Dir = process.env.POKO_D1_DIR ?? join(process.cwd(), 'backend', 'storage', 'd1', 'schema');

  // P6 D3 (P0-2): refuse-to-boot, mirroring the host's own refusal
  // (server/host/main.cpp). Without POKO_TICKET_SECRET the only boot path
  // is the explicit dev-mode flag — never a silent committed constant.
  const boot = resolveBootSecret(process.env);
  if (!boot.ok) {
    console.error(
      'error: no POKO_TICKET_SECRET. Set it to start (or POKOX_DEV_MODE=1 to allow the local dev default).',
    );
    process.exit(2);
  }
  const secret = boot.secret;

  // D4 (OD-5): the release-record Ed25519 key comes from its own secret.
  // Without it the release key derives from the ticket secret — the shared
  // root the spec's P0-1 fix is meant to cut — so say so loudly; only dev
  // boots are allowed to run that way.
  const releaseSecret = (process.env.POKO_RELEASE_SECRET ?? '').trim();
  if (!releaseSecret) {
    if (process.env.POKOX_DEV_MODE === '1') {
      console.error(
        'warning: no POKO_RELEASE_SECRET — release records are signed under the ticket secret (dev mode only)',
      );
    } else {
      console.error(
        'error: no POKO_RELEASE_SECRET. Set it to start (or POKOX_DEV_MODE=1 for the local dev default).',
      );
      process.exit(2);
    }
  }

  // Exchange wiring (OD-4 P5 D2): pg is imported lazily so a dependency-free
  // local run without POKOX_PG_URI still boots — the exchange routes then
  // answer 503 (fail closed). A broken pg install is logged loudly, never
  // silently ignored.
  let exchange: { sql: ExchangeSql } | undefined;
  if (process.env.POKOX_PG_URI) {
    // P6 D3 (P1-2): TLS is verified by default; only an explicit
    // sslmode=disable DSN opts out, and that says so at boot.
    const tls = pgTlsOptions(process.env.POKOX_PG_URI);
    if (tls.verificationDisabled) {
      console.error('Postgres TLS certificate verification DISABLED (sslmode=disable in POKOX_PG_URI)');
    }
    const caPath = (
      process.env.POKOX_PG_CA_CERT ||
      process.env.AIVEN_3_CA_CERT ||
      process.env.AIVEN_1_CA_CERT ||
      process.env.AIVEN_2_CA_CERT ||
      ''
    ).trim();
    let connStr = process.env.POKOX_PG_URI;
    let sslOption: { rejectUnauthorized: boolean; ca?: string } | undefined = tls.ssl;
    if (!tls.verificationDisabled && caPath && existsSync(caPath)) {
      try {
        const parsed = new URL(connStr);
        parsed.searchParams.delete('sslmode');
        connStr = parsed.toString();
      } catch {
        // leave connStr as-is
      }
      sslOption = { ca: readFileSync(caPath, 'utf8'), rejectUnauthorized: true };
    }
    try {
      const pgSpecifier = 'pg';
      const pg = (await import(pgSpecifier)).default;
      const pool = new pg.Pool({
        connectionString: connStr,
        max: pgPoolMax(process.env.POKOX_PG_POOL_MAX),
        // sslmode=disable (hermetic test databases) opts out — libpq semantics.
        ssl: sslOption,
      });
      pool.on('error', () => {});
      exchange = { sql: pgExchangeSql(pool) };
    } catch (err) {
      console.error('Exchange disabled: pg unavailable or unusable', err);
    }
  }

  // OD-5 D4 (T-2) rate-store wiring: POKOX_VALKEY_URI set → the Valkey-backed
  // store (the row-11 fix — quota survives a restart); unset → nothing here,
  // and the server keeps its per-process in-memory store, so a dependency-free
  // local run boots exactly as before. The redis package is imported lazily
  // here (this is the only import site; it resolves from the control plane's
  // node_modules) and handed to the factory, for the same reason pg is. A
  // connect failure is logged loudly and the server still boots: the store
  // fails closed (deny with Retry-After), never open — the documented D5
  // posture.
  let rateLimits: RateLimitStoreLike | undefined;
  let nonceReplay: NonceReplayStore | undefined;
  let closeValkey: (() => Promise<void>) | undefined;
  if (process.env.POKOX_VALKEY_URI?.trim()) {
    try {
      const redisSpecifier = 'redis';
      const redisMod = (await import(redisSpecifier)) as unknown as ValkeyModuleLike;
      const wired = await createValkeyClient({ uri: process.env.POKOX_VALKEY_URI.trim() }, redisMod);
      const keyPrefix = process.env.POKOX_VALKEY_PREFIX?.trim() || 'pokox:rl:';
      rateLimits = new ValkeyRateLimitStore({ client: wired.client, keyPrefix });
      const rawClient = wired.client as unknown as {
        set?: (k: string, v: string, opts: { PX: number; NX: boolean }) => Promise<string | null>;
      };
      if (typeof rawClient.set === 'function') {
        const noncePrefix = `${keyPrefix}nonce:`;
        nonceReplay = {
          async claimNonce(nonce: string, ttlMs: number): Promise<boolean> {
            const res = await rawClient.set!(`${noncePrefix}${nonce}`, '1', { PX: ttlMs, NX: true });
            return res === 'OK';
          },
        };
      }
      closeValkey = wired.close;
    } catch (err) {
      console.error('Valkey rate store unavailable — rate limiting fails closed (deny with Retry-After)', err);
    }
  }

  const { server } = createControlPlaneServer({
    port,
    dbPath: join(dataDir, 'control.sqlite'),
    r2Dir: join(dataDir, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret: secret,
    // D4: the release-record signing key. Dev mode falls back to the ticket
    // secret; production requires the dedicated POKO_RELEASE_SECRET (above).
    releaseSecret: releaseSecret || undefined,
    // D4: the ops read path is wired only when a moderation DSN exists;
    // otherwise the routes answer 503 fail-closed. The moderation stores
    // (backend `cases`, portal.moderation_events) share the portal's
    // Postgres — the dedicated variable wins when both are set.
    moderationSource: createModerationSourceFromEnv(),
    playerSource: createPlayerSourceFromEnv(),
    exchange,
    rateLimits,
    nonceReplay,
  });

  // A process that holds the port holds the connection; close it when the
  // HTTP server closes so a graceful stop does not hang on the socket.
  if (closeValkey) server.on('close', () => void closeValkey().catch(() => {}));

  // Strictly longer than Nginx upstream keepalive_timeout (50s) to prevent
  // 502 races where Nginx reuses a socket Node just closed.
  server.keepAliveTimeout = 65_000;

  const bindHost = process.env.BIND_HOST?.trim() || '127.0.0.1';
  server.listen(port, bindHost, () => {
    console.log(`PokoX Control Plane listening on http://${bindHost}:${port}`);
  });

  // Graceful shutdown: stop accepting new connections, drain in-flight
  // requests, and trigger server 'close' (which clears timers, closes SQLite,
  // and closes Valkey). Force-exit after 10s if a socket hangs.
  let shuttingDown = false;
  const shutdown = (signal: string) => {
    if (shuttingDown) return;
    shuttingDown = true;
    console.log(`Received ${signal}, shutting down gracefully...`);
    const timer = setTimeout(() => process.exit(1), 10_000);
    timer.unref();
    server.close(() => {
      clearTimeout(timer);
      process.exit(0);
    });
  };
  process.on('SIGTERM', () => shutdown('SIGTERM'));
  process.on('SIGINT', () => shutdown('SIGINT'));
}
