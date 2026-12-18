import assert from 'node:assert/strict';
import test from 'node:test';
import { AppwriteClient, createAppwriteConfigFromEnv } from '../src/appwrite.ts';

test('createAppwriteConfigFromEnv reads APPWRITE_* variables', () => {
  const cfg = createAppwriteConfigFromEnv({
    APPWRITE_ENDPOINT: 'https://sgp.cloud.appwrite.io/v1/',
    APPWRITE_PROJECT_ID: '6b229afc0017f7ac6770',
    APPWRITE_API_KEY: 'secret_key',
  });
  assert.equal(cfg.endpoint, 'https://sgp.cloud.appwrite.io/v1');
  assert.equal(cfg.projectId, '6b229afc0017f7ac6770');
  assert.equal(cfg.apiKey, 'secret_key');

  assert.throws(() => createAppwriteConfigFromEnv({}), /missing_appwrite_project_id/);
});

test('AppwriteClient sends X-Appwrite-Project and X-Appwrite-Key headers', async () => {
  const calls: Array<{ url: string; method: string; project: string | null; key: string | null; body?: string }> = [];
  const mockFetch = async (url: string, init?: RequestInit): Promise<Response> => {
    const headers = new Headers(init?.headers);
    calls.push({
      url,
      method: init?.method ?? 'GET',
      project: headers.get('x-appwrite-project'),
      key: headers.get('x-appwrite-key'),
      body: typeof init?.body === 'string' ? init.body : undefined,
    });
    return new Response(JSON.stringify({ ok: true }), {
      status: 200,
      headers: { 'content-type': 'application/json' },
    });
  };

  const anonClient = new AppwriteClient(
    { endpoint: 'https://sgp.cloud.appwrite.io/v1', projectId: '6b229afc0017f7ac6770' },
    mockFetch,
  );
  await anonClient.ping();
  assert.equal(calls[0].url, 'https://sgp.cloud.appwrite.io/v1/ping');
  assert.equal(calls[0].project, '6b229afc0017f7ac6770');
  assert.equal(calls[0].key, null);
  assert.rejects(() => anonClient.listDatabases(), /missing_appwrite_api_key/);

  const adminClient = new AppwriteClient(
    {
      endpoint: 'https://sgp.cloud.appwrite.io/v1',
      projectId: '6b229afc0017f7ac6770',
      apiKey: 'srv_key',
    },
    mockFetch,
  );
  await adminClient.createDocument('db1', 'col1', 'unique()', { hello: 'pokox' });
  assert.equal(calls[1].method, 'POST');
  assert.equal(calls[1].url, 'https://sgp.cloud.appwrite.io/v1/databases/db1/collections/col1/documents');
  assert.equal(calls[1].key, 'srv_key');
  assert.deepEqual(JSON.parse(calls[1].body ?? '{}'), {
    documentId: 'unique()',
    data: { hello: 'pokox' },
  });
});
