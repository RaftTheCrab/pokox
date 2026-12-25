import { createHmac, randomBytes, timingSafeEqual } from 'node:crypto';

export interface AblyParsedKey {
  appId: string;
  keyId: string;
  keyName: string;
  keySecret: string;
}

export interface AblyConfig {
  apiKey: string;
  restUrl?: string;
  defaultTtlMs?: number;
}

export type AblyPermission = 'publish' | 'subscribe' | 'presence' | 'history' | 'stats';
export type AblyCapabilities = Record<string, AblyPermission[]>;
export type PokoAblyRole = 'player' | 'developer' | 'server';

export interface AblyTokenRequest {
  keyName: string;
  ttl: number;
  timestamp: number;
  capability: string;
  clientId: string;
  nonce: string;
  mac: string;
}

export interface CreateTokenRequestParams {
  clientId: string;
  capabilities: AblyCapabilities;
  ttlMs?: number;
  timestampMs?: number;
  nonce?: string;
}

export interface AblyMessageInput {
  name: string;
  data: unknown;
  clientId?: string;
  id?: string;
}

export type FetchLike = (input: string, init?: RequestInit) => Promise<Response>;

const DEFAULT_REST_URL = 'https://rest.ably.io';
const DEFAULT_TTL_MS = 3_600_000;
const MAX_TTL_MS = 24 * 3_600_000;

/**
 * Parses an Ably API key of the form `<appId>.<keyId>:<keySecret>`.
 */
export function parseAblyApiKey(apiKey: string): AblyParsedKey {
  const trimmed = apiKey.trim();
  const colonIdx = trimmed.indexOf(':');
  if (colonIdx <= 0 || colonIdx === trimmed.length - 1) {
    throw new Error('invalid_ably_api_key_format');
  }
  const keyName = trimmed.slice(0, colonIdx);
  const keySecret = trimmed.slice(colonIdx + 1);
  const dotIdx = keyName.indexOf('.');
  if (dotIdx <= 0 || dotIdx === keyName.length - 1) {
    throw new Error('invalid_ably_key_name');
  }
  return {
    appId: keyName.slice(0, dotIdx),
    keyId: keyName.slice(dotIdx + 1),
    keyName,
    keySecret,
  };
}

/**
 * Loads Ably configuration from environment variables.
 */
export function createAblyConfigFromEnv(env: Record<string, string | undefined> = process.env): AblyConfig {
  const apiKey = env.ABLY_API_KEY?.trim() ?? '';
  if (!apiKey) {
    throw new Error('missing_ably_api_key');
  }
  const rawTtl = env.ABLY_DEFAULT_TTL_MS ? Number(env.ABLY_DEFAULT_TTL_MS) : DEFAULT_TTL_MS;
  return {
    apiKey,
    restUrl: env.ABLY_REST_URL?.trim() || DEFAULT_REST_URL,
    defaultTtlMs: Number.isFinite(rawTtl) && rawTtl > 0 ? rawTtl : DEFAULT_TTL_MS,
  };
}

/**
 * Builds least-privilege Ably channel capabilities for a PokoX role.
 */
export function buildPokoCapabilities(
  role: PokoAblyRole,
  userId: string,
  options: { partyId?: string; extra?: AblyCapabilities } = {},
): AblyCapabilities {
  if (!userId.trim()) {
    throw new Error('missing_user_id');
  }

  let base: AblyCapabilities;
  if (role === 'server') {
    base = {
      'match:*': ['publish', 'subscribe', 'presence'],
      'party:*': ['publish', 'subscribe', 'presence'],
      'presence:*': ['publish', 'subscribe', 'presence'],
      'system:*': ['publish', 'subscribe'],
      'publish:*': ['publish', 'subscribe'],
    };
  } else if (role === 'developer') {
    base = {
      [`match:queue:${userId}`]: ['subscribe'],
      [`publish:status:${userId}`]: ['subscribe'],
      'presence:lobby': ['subscribe', 'presence'],
      'system:status': ['subscribe'],
    };
  } else {
    base = {
      [`match:queue:${userId}`]: ['subscribe'],
      'presence:lobby': ['subscribe', 'presence'],
      'system:status': ['subscribe'],
    };
  }

  if (options.partyId) {
    base[`party:${options.partyId}`] = ['publish', 'subscribe', 'presence'];
  }

  if (options.extra) {
    for (const [channel, perms] of Object.entries(options.extra)) {
      base[channel] = [...perms];
    }
  }

  return base;
}

function buildTokenSigningText(req: Omit<AblyTokenRequest, 'mac'>): string {
  return (
    `${req.keyName}\n` +
    `${req.ttl}\n` +
    `${req.capability}\n` +
    `${req.clientId}\n` +
    `${req.timestamp}\n` +
    `${req.nonce}\n`
  );
}

/**
 * Signs an Ably TokenRequest using HMAC-SHA256 per Ably auth spec.
 */
export function createAblyTokenRequest(config: AblyConfig, params: CreateTokenRequestParams): AblyTokenRequest {
  const parsed = parseAblyApiKey(config.apiKey);
  const clientId = params.clientId.trim();
  if (!clientId) {
    throw new Error('missing_client_id');
  }

  const ttl = Math.min(Math.max(1, Math.floor(params.ttlMs ?? config.defaultTtlMs ?? DEFAULT_TTL_MS)), MAX_TTL_MS);
  const timestamp = Math.floor(params.timestampMs ?? Date.now());
  const nonce = params.nonce ?? randomBytes(16).toString('hex');
  const capability = JSON.stringify(params.capabilities);

  const unsigned: Omit<AblyTokenRequest, 'mac'> = {
    keyName: parsed.keyName,
    ttl,
    timestamp,
    capability,
    clientId,
    nonce,
  };

  const mac = createHmac('sha256', parsed.keySecret)
    .update(buildTokenSigningText(unsigned), 'utf8')
    .digest('base64');

  return { ...unsigned, mac };
}

/**
 * Verifies an Ably TokenRequest MAC in constant time.
 */
export function verifyAblyTokenRequestMac(config: AblyConfig, tokenRequest: AblyTokenRequest): boolean {
  const parsed = parseAblyApiKey(config.apiKey);
  if (tokenRequest.keyName !== parsed.keyName) {
    return false;
  }
  const expected = createHmac('sha256', parsed.keySecret)
    .update(buildTokenSigningText(tokenRequest), 'utf8')
    .digest();
  const actual = Buffer.from(tokenRequest.mac, 'base64');
  if (expected.length !== actual.length) {
    return false;
  }
  return timingSafeEqual(expected, actual);
}

/**
 * Lightweight Ably REST client for publishing messages and reading presence/channel status.
 */
export class AblyRestClient {
  private readonly parsedKey: AblyParsedKey;
  private readonly restUrl: string;
  private readonly authHeader: string;
  private readonly fetchImpl: FetchLike;

  constructor(config: AblyConfig, fetchImpl: FetchLike = globalThis.fetch) {
    this.parsedKey = parseAblyApiKey(config.apiKey);
    this.restUrl = (config.restUrl || DEFAULT_REST_URL).replace(/\/+$/, '');
    this.authHeader = `Basic ${Buffer.from(`${this.parsedKey.keyName}:${this.parsedKey.keySecret}`, 'utf8').toString('base64')}`;
    this.fetchImpl = fetchImpl;
  }

  async publish(channel: string, name: string, data: unknown, clientId?: string): Promise<unknown> {
    const payload: AblyMessageInput = { name, data };
    if (clientId) {
      payload.clientId = clientId;
    }
    return this.request('POST', `/channels/${encodeURIComponent(channel)}/messages`, payload);
  }

  async publishBatch(channel: string, messages: AblyMessageInput[]): Promise<unknown> {
    if (messages.length === 0) {
      throw new Error('empty_message_batch');
    }
    return this.request('POST', `/channels/${encodeURIComponent(channel)}/messages`, messages);
  }

  async getPresence(channel: string): Promise<unknown> {
    return this.request('GET', `/channels/${encodeURIComponent(channel)}/presence`);
  }

  async getChannelStatus(channel: string): Promise<unknown> {
    return this.request('GET', `/channels/${encodeURIComponent(channel)}`);
  }

  private async request(method: 'GET' | 'POST', path: string, body?: unknown): Promise<unknown> {
    const headers: Record<string, string> = {
      authorization: this.authHeader,
      accept: 'application/json',
    };
    const init: RequestInit = { method, headers };
    if (body !== undefined) {
      headers['content-type'] = 'application/json; charset=utf-8';
      init.body = JSON.stringify(body);
    }

    const res = await this.fetchImpl(`${this.restUrl}${path}`, init);
    const text = await res.text();
    const parsed = text ? JSON.parse(text) : null;
    if (!res.ok) {
      const err = new Error(`ably_rest_error_${res.status}`);
      (err as Error & { status?: number; details?: unknown }).status = res.status;
      (err as Error & { status?: number; details?: unknown }).details = parsed;
      throw err;
    }
    return parsed;
  }
}
