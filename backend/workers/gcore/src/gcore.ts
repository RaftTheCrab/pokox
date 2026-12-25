import { createHash, timingSafeEqual } from 'node:crypto';

export interface GcoreConfig {
  apiToken: string;
  apiBaseUrl?: string;
  cdnResourceId?: string;
  cdnDomain?: string;
  secureTokenSecret?: string;
}

export interface SignGcoreUrlParams {
  path: string;
  secret: string;
  expiresAtSec: number;
  domain?: string;
  clientIp?: string;
}

export type FetchLike = (input: string, init?: RequestInit) => Promise<Response>;

const DEFAULT_API_BASE_URL = 'https://api.gcore.com';

/**
 * Loads Gcore configuration from environment variables.
 */
export function createGcoreConfigFromEnv(env: Record<string, string | undefined> = process.env): GcoreConfig {
  const apiToken = env.GCORE_API_TOKEN?.trim() ?? '';
  if (!apiToken) {
    throw new Error('missing_gcore_api_token');
  }
  return {
    apiToken,
    apiBaseUrl: env.GCORE_API_BASE_URL?.trim() || DEFAULT_API_BASE_URL,
    cdnResourceId: env.GCORE_CDN_RESOURCE_ID?.trim() || undefined,
    cdnDomain: env.GCORE_CDN_DOMAIN?.trim() || undefined,
    secureTokenSecret: env.GCORE_SECURE_TOKEN_SECRET?.trim() || undefined,
  };
}

function normalizePath(path: string): string {
  const trimmed = path.trim();
  if (!trimmed) {
    throw new Error('empty_cdn_path');
  }
  return trimmed.startsWith('/') ? trimmed : `/${trimmed}`;
}

function computeSecureLinkDigest(path: string, expiresAtSec: number, secret: string, clientIp?: string): string {
  const ipPart = clientIp ? clientIp.trim() : '';
  const payload = `${expiresAtSec}${path}${ipPart} ${secret}`;
  return createHash('md5')
    .update(payload, 'utf8')
    .digest('base64')
    .replace(/\+/g, '-')
    .replace(/\//g, '_')
    .replace(/=+$/g, '');
}

/**
 * Signs a Gcore CDN URL using nginx/Gcore secure-link MD5 token format.
 */
export function signGcoreSecureUrl(params: SignGcoreUrlParams): string {
  if (!params.secret.trim()) {
    throw new Error('missing_gcore_secure_token_secret');
  }
  const normalizedPath = normalizePath(params.path);
  const expires = Math.floor(params.expiresAtSec);
  const md5 = computeSecureLinkDigest(normalizedPath, expires, params.secret, params.clientIp);
  const query = `md5=${md5}&expires=${expires}`;

  if (params.domain) {
    const base = params.domain.replace(/\/+$/, '');
    const origin = base.startsWith('http://') || base.startsWith('https://') ? base : `https://${base}`;
    return `${origin}${normalizedPath}?${query}`;
  }
  return `${normalizedPath}?${query}`;
}

/**
 * Verifies a Gcore secure-link URL or path+query in constant time.
 */
export function verifyGcoreSecureUrl(
  rawUrl: string,
  secret: string,
  options: { nowSec?: number; clientIp?: string } = {},
): boolean {
  if (!secret.trim()) {
    return false;
  }
  const parsed = new URL(rawUrl, 'https://cdn.invalid');
  const md5 = parsed.searchParams.get('md5');
  const expiresRaw = parsed.searchParams.get('expires');
  if (!md5 || !expiresRaw) {
    return false;
  }

  const expires = Number(expiresRaw);
  if (!Number.isFinite(expires) || expires <= 0) {
    return false;
  }
  const nowSec = Math.floor(options.nowSec ?? Date.now() / 1000);
  if (nowSec > expires) {
    return false;
  }

  const expected = computeSecureLinkDigest(parsed.pathname, expires, secret, options.clientIp);
  const a = Buffer.from(expected, 'utf8');
  const b = Buffer.from(md5, 'utf8');
  if (a.length !== b.length) {
    return false;
  }
  return timingSafeEqual(a, b);
}

/**
 * Extracts the client IP from Gcore / edge proxy headers.
 */
export function extractEdgeClientIp(headers: Record<string, string | string[] | undefined>): string | null {
  const pick = (name: string): string | undefined => {
    const val = headers[name] ?? headers[name.toLowerCase()];
    if (Array.isArray(val)) return val[0];
    return val;
  };

  const realIp = pick('x-real-ip')?.trim();
  if (realIp) return realIp;

  const cfIp = pick('cf-connecting-ip')?.trim();
  if (cfIp) return cfIp;

  const xff = pick('x-forwarded-for');
  if (xff) {
    const first = xff.split(',')[0]?.trim();
    if (first) return first;
  }
  return null;
}

/**
 * Standard PokoX edge security headers (aligned with spec 15 & spec 24).
 */
export function buildEdgeSecurityHeaders(): Record<string, string> {
  return {
    'strict-transport-security': 'max-age=63072000; includeSubDomains; preload',
    'x-content-type-options': 'nosniff',
    'x-frame-options': 'DENY',
    'referrer-policy': 'no-referrer',
    'content-security-policy': "default-src 'none'; frame-ancestors 'none'",
  };
}

/**
 * Gcore CDN REST API client for cache purging and resource inspection.
 */
export class GcoreCdnClient {
  private readonly apiToken: string;
  private readonly apiBaseUrl: string;
  private readonly defaultResourceId?: string;
  private readonly fetchImpl: FetchLike;

  constructor(config: GcoreConfig, fetchImpl: FetchLike = globalThis.fetch) {
    if (!config.apiToken.trim()) {
      throw new Error('missing_gcore_api_token');
    }
    this.apiToken = config.apiToken.trim();
    this.apiBaseUrl = (config.apiBaseUrl || DEFAULT_API_BASE_URL).replace(/\/+$/, '');
    this.defaultResourceId = config.cdnResourceId?.trim() || undefined;
    this.fetchImpl = fetchImpl;
  }

  async purgePaths(paths: string[], resourceId?: string): Promise<unknown> {
    if (paths.length === 0) {
      throw new Error('empty_purge_paths');
    }
    const id = this.requireResourceId(resourceId);
    const normalized = paths.map(normalizePath);
    return this.request('POST', `/cdn/resources/${encodeURIComponent(id)}/purge`, { paths: normalized });
  }

  async purgeUrls(urls: string[], resourceId?: string): Promise<unknown> {
    if (urls.length === 0) {
      throw new Error('empty_purge_urls');
    }
    const id = this.requireResourceId(resourceId);
    return this.request('POST', `/cdn/resources/${encodeURIComponent(id)}/purge`, { urls });
  }

  async purgeReleaseArtifacts(gameId: string, word: string, resourceId?: string): Promise<unknown> {
    return this.purgePaths(
      ['/v1/catalog', `/v1/games/${encodeURIComponent(gameId)}/manifest`, `/w/${encodeURIComponent(word)}`],
      resourceId,
    );
  }

  async getResourceStatus(resourceId?: string): Promise<unknown> {
    const id = this.requireResourceId(resourceId);
    return this.request('GET', `/cdn/resources/${encodeURIComponent(id)}`);
  }

  private requireResourceId(resourceId?: string): string {
    const id = (resourceId ?? this.defaultResourceId ?? '').trim();
    if (!id) {
      throw new Error('missing_gcore_cdn_resource_id');
    }
    return id;
  }

  private async request(method: 'GET' | 'POST', path: string, body?: unknown): Promise<unknown> {
    const headers: Record<string, string> = {
      authorization: `APIKey ${this.apiToken}`,
      accept: 'application/json',
    };
    const init: RequestInit = { method, headers };
    if (body !== undefined) {
      headers['content-type'] = 'application/json; charset=utf-8';
      init.body = JSON.stringify(body);
    }

    const res = await this.fetchImpl(`${this.apiBaseUrl}${path}`, init);
    const text = await res.text();
    const parsed = text ? JSON.parse(text) : null;
    if (!res.ok) {
      const err = new Error(`gcore_api_error_${res.status}`);
      (err as Error & { status?: number; details?: unknown }).status = res.status;
      (err as Error & { status?: number; details?: unknown }).details = parsed;
      throw err;
    }
    return parsed;
  }
}
