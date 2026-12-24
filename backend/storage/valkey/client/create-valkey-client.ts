// OD-5 D4 (T-2) — the node-redis client for the Valkey-backed rate store.
//
// Kept separate from the store so tests can hand the store a fake and the
// server keeps only this seam. The `redis` package is imported by the CALLER
// (server.ts, lazily — it resolves from the control plane's node_modules,
// this scaffold has none) and handed in here, so a server booted without
// POKOX_VALKEY_URI never loads it.
//
// The client is tuned for the rate-limit seam's fail-closed posture:
//   - disableOfflineQueue: a command issued while disconnected is rejected
//     immediately (the store turns that into a bounded deny) instead of
//     queueing until a reconnect that may never come;
//   - socketTimeout bounds a wedged connection so a hit() cannot hang a
//     request indefinitely;
//   - connectTimeout bounds the first connect.
// Connection lifecycle (connect, quit) belongs to the caller — the server
// wires one client per process and closes it with the HTTP server.
import type { ValkeyCommands, ValkeyMulti } from '../ratelimit/valkey-rate-limit-store.ts';

/** Structural slice of the `redis` module this factory needs. */
export interface ValkeyModuleLike {
  createClient: (options: Record<string, unknown>) => ValkeyClientLike;
}

export interface ValkeyClientLike {
  connect(): Promise<void>;
  on(event: string, listener: (err: Error) => void): unknown;
  quit(): Promise<unknown>;
  multi(): ValkeyMulti;
}

export interface ValkeyClientConfig {
  uri: string;
}

export interface ValkeyClientFactoryResult {
  /** The connected client; satisfies ValkeyRateLimitStore's needs. */
  client: ValkeyCommands;
  /** Flushes the socket and closes the connection. */
  close: () => Promise<void>;
}

/**
 * Creates (and connects) the redis client for the rate store.
 */
export async function createValkeyClient(config: ValkeyClientConfig, mod: ValkeyModuleLike): Promise<ValkeyClientFactoryResult> {
  const client = mod.createClient({
    url: config.uri,
    disableOfflineQueue: true,
    socketTimeout: 2_000,
    connectTimeout: 5_000,
  });
  client.on('error', (err: Error) => {
    // Emitted per failed reconnect attempt; the store's bounded warning is
    // the operator-facing signal, this keeps the cause on record.
    console.error('Valkey client error', err.message);
  });
  await client.connect();
  return {
    client,
    close: async () => {
      await client.quit();
    },
  };
}
