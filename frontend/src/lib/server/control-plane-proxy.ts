// Shared Web BFF -> Control Plane forward helper for migrating P1-P3 routes.
// Always stamps `x-pokox-surface: web` (enforced by backend/workers/control/src/guard.ts)
// and enforces a bounded timeout so hung upstream calls never stall Workers.
import { controlPlaneBaseUrl, webControlPlaneHeaders } from '@/lib/games/ticket';

export interface ProxyJsonResult<T> {
  ok: true;
  status: number;
  data: T;
}

export interface ProxyJsonFailure {
  ok: false;
  status: number;
  error: string;
}

export type ProxyResult<T> = ProxyJsonResult<T> | ProxyJsonFailure;

export async function forwardToControlPlane<T>(
  path: string,
  init: {
    method?: 'GET' | 'POST' | 'PUT' | 'PATCH' | 'DELETE';
    body?: unknown;
    extraHeaders?: Record<string, string>;
    timeoutMs?: number;
  } = {},
): Promise<ProxyResult<T>> {
  const baseUrl = controlPlaneBaseUrl();
  if (!baseUrl) {
    return { ok: false, status: 503, error: 'Control plane is not configured.' };
  }

  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), init.timeoutMs ?? 4000);
  try {
    const headers: Record<string, string> = {
      ...webControlPlaneHeaders(),
      ...(init.extraHeaders ?? {}),
    };
    let bodyStr: string | undefined;
    if (init.body !== undefined) {
      headers['content-type'] = 'application/json';
      bodyStr = JSON.stringify(init.body);
    }

    const res = await fetch(`${baseUrl}${path}`, {
      method: init.method ?? 'GET',
      headers,
      body: bodyStr,
      signal: controller.signal,
      cache: 'no-store',
    });

    const data = (await res.json().catch(() => null)) as T | { error?: string } | null;
    if (!res.ok) {
      const errMsg =
        data && typeof data === 'object' && 'error' in data && typeof data.error === 'string'
          ? data.error
          : `Upstream error (${res.status}).`;
      return { ok: false, status: res.status, error: errMsg };
    }
    return { ok: true, status: res.status, data: data as T };
  } catch {
    return { ok: false, status: 502, error: 'Control plane unavailable.' };
  } finally {
    clearTimeout(timeout);
  }
}
