export interface AppwriteConfig {
  endpoint: string;
  projectId: string;
  apiKey?: string;
}

export type FetchLike = (input: string, init?: RequestInit) => Promise<Response>;

const DEFAULT_ENDPOINT = 'https://cloud.appwrite.io/v1';

/**
 * Loads Appwrite configuration from environment variables.
 */
export function createAppwriteConfigFromEnv(env: Record<string, string | undefined> = process.env): AppwriteConfig {
  const projectId = env.APPWRITE_PROJECT_ID?.trim() ?? '';
  if (!projectId) {
    throw new Error('missing_appwrite_project_id');
  }
  return {
    endpoint: (env.APPWRITE_ENDPOINT?.trim() || DEFAULT_ENDPOINT).replace(/\/+$/, ''),
    projectId,
    apiKey: env.APPWRITE_API_KEY?.trim() || undefined,
  };
}

/**
 * Lightweight zero-dependency Appwrite REST client for PokoX backend workers.
 */
export class AppwriteClient {
  private readonly endpoint: string;
  private readonly projectId: string;
  private readonly apiKey?: string;
  private readonly fetchImpl: FetchLike;

  constructor(config: AppwriteConfig, fetchImpl: FetchLike = globalThis.fetch) {
    if (!config.projectId.trim()) {
      throw new Error('missing_appwrite_project_id');
    }
    this.endpoint = (config.endpoint || DEFAULT_ENDPOINT).replace(/\/+$/, '');
    this.projectId = config.projectId.trim();
    this.apiKey = config.apiKey?.trim() || undefined;
    this.fetchImpl = fetchImpl;
  }

  /**
   * Verifies connectivity to the Appwrite project (counts as the onboarding ping).
   */
  async ping(): Promise<unknown> {
    return this.request('GET', '/ping');
  }

  /**
   * Lists databases in the project (requires server API key with databases.read).
   */
  async listDatabases(): Promise<unknown> {
    this.requireApiKey();
    return this.request('GET', '/databases');
  }

  /**
   * Creates a document in an Appwrite database collection (requires server API key).
   */
  async createDocument(
    databaseId: string,
    collectionId: string,
    documentId: string,
    data: Record<string, unknown>,
    permissions?: string[],
  ): Promise<unknown> {
    this.requireApiKey();
    const payload: Record<string, unknown> = { documentId, data };
    if (permissions) {
      payload.permissions = permissions;
    }
    return this.request(
      'POST',
      `/databases/${encodeURIComponent(databaseId)}/collections/${encodeURIComponent(collectionId)}/documents`,
      payload,
    );
  }

  /**
   * Lists documents in an Appwrite database collection (requires server API key).
   */
  async listDocuments(databaseId: string, collectionId: string): Promise<unknown> {
    this.requireApiKey();
    return this.request(
      'GET',
      `/databases/${encodeURIComponent(databaseId)}/collections/${encodeURIComponent(collectionId)}/documents`,
    );
  }

  private requireApiKey(): void {
    if (!this.apiKey) {
      throw new Error('missing_appwrite_api_key');
    }
  }

  private async request(method: 'GET' | 'POST' | 'DELETE', path: string, body?: unknown): Promise<unknown> {
    const headers: Record<string, string> = {
      'x-appwrite-project': this.projectId,
      accept: 'application/json',
    };
    if (this.apiKey) {
      headers['x-appwrite-key'] = this.apiKey;
    }
    const init: RequestInit = { method, headers };
    if (body !== undefined) {
      headers['content-type'] = 'application/json; charset=utf-8';
      init.body = JSON.stringify(body);
    }

    const res = await this.fetchImpl(`${this.endpoint}${path}`, init);
    const text = await res.text();
    const contentType = res.headers.get('content-type') ?? '';
    let parsed: unknown = text || null;
    if (text && contentType.includes('application/json')) {
      parsed = JSON.parse(text);
    }
    if (!res.ok) {
      const err = new Error(`appwrite_api_error_${res.status}`);
      (err as Error & { status?: number; details?: unknown }).status = res.status;
      (err as Error & { status?: number; details?: unknown }).details = parsed;
      throw err;
    }
    return parsed;
  }
}
