import { afterEach, describe, expect, it, vi } from 'vitest';
import {
  backoffMs,
  encodeChat,
  encodePing,
  encodeSignin,
  encodeWatch,
  getSharedSessionWs,
  MAX_CHAT_CHARS,
  parseServerLine,
  presenceRowFromEvent,
  RECONNECT_CAP_MS,
  sessionWsUrl,
  SessionWsClient,
  SharedSessionWs,
} from '@/lib/session-ws';

describe('encode', () => {
  it('builds a SIGNIN line', () => {
    expect(encodeSignin('alice')).toBe('SIGNIN alice');
  });

  it('builds a bare WATCH line (sent only after SIGNIN succeeds)', () => {
    expect(encodeWatch()).toBe('WATCH');
  });

  it('builds a CHAT line with the message as rest-of-line', () => {
    expect(encodeChat('hello world, spaces and: all!')).toBe('CHAT hello world, spaces and: all!');
  });

  it('builds a PING line', () => {
    expect(encodePing()).toBe('PING');
  });

  it('keeps the chat bound at the host limit (256)', () => {
    expect(MAX_CHAT_CHARS).toBe(256);
  });
});

describe('parseServerLine', () => {
  it('parses OK SIGNIN with the user id', () => {
    const event = parseServerLine('OK SIGNIN alice');
    expect(event).toEqual({ kind: 'reply', ok: true, verb: 'SIGNIN', args: ['alice'] });
  });

  it('parses OK WATCH', () => {
    expect(parseServerLine('OK WATCH')).toEqual({ kind: 'reply', ok: true, verb: 'WATCH', args: [] });
  });

  it('parses OK PONG', () => {
    expect(parseServerLine('OK PONG')).toEqual({ kind: 'reply', ok: true, verb: 'PONG', args: [] });
  });

  it('parses ERR reasons', () => {
    expect(parseServerLine('ERR chat too-long')).toEqual({ kind: 'error', reason: 'chat too-long' });
    expect(parseServerLine('ERR sign-in-first')).toEqual({ kind: 'error', reason: 'sign-in-first' });
  });

  it('parses a CHAT relay with spaces in the message', () => {
    expect(parseServerLine('CHAT bob hi there, friend')).toEqual({
      kind: 'chat',
      uid: 'bob',
      text: 'hi there, friend',
    });
  });

  it('rejects a CHAT line with no text (the host never sends one)', () => {
    expect(parseServerLine('CHAT bob')).toBeNull();
  });

  it('parses PRESENCE online without a game id', () => {
    expect(parseServerLine('PRESENCE alice online')).toEqual({
      kind: 'presence',
      userId: 'alice',
      state: 'online',
      gameId: null,
    });
  });

  it('parses PRESENCE in-game with the game id', () => {
    expect(parseServerLine('PRESENCE alice in-game poko-arena')).toEqual({
      kind: 'presence',
      userId: 'alice',
      state: 'in-game',
      gameId: 'poko-arena',
    });
  });

  it('parses PRESENCE offline', () => {
    expect(parseServerLine('PRESENCE alice offline')).toEqual({
      kind: 'presence',
      userId: 'alice',
      state: 'offline',
      gameId: null,
    });
  });

  it('returns null for unknown verbs and empty lines', () => {
    expect(parseServerLine('SOMETHINGELSE x')).toBeNull();
    expect(parseServerLine('PRESENCE alice sideways')).toBeNull();
    expect(parseServerLine('')).toBeNull();
    expect(parseServerLine('   ')).toBeNull();
  });
});

describe('presenceRowFromEvent', () => {
  const event = (state: 'online' | 'in-game' | 'offline', gameId: string | null = null) =>
    parseServerLine(`PRESENCE alice ${state}${gameId ? ` ${gameId}` : ''}`)! as Extract<
      ReturnType<typeof parseServerLine>,
      { kind: 'presence' }
    >;

  it('maps an online event to a worker-shaped row', () => {
    expect(presenceRowFromEvent(event('online'), 5)).toEqual({
      user_id: 'alice',
      state: 'online',
      game_id: null,
      last_seen: 5,
    });
  });

  it('maps an in-game event with its game id', () => {
    expect(presenceRowFromEvent(event('in-game', 'poko-arena'), 6)).toEqual({
      user_id: 'alice',
      state: 'in-game',
      game_id: 'poko-arena',
      last_seen: 6,
    });
  });

  it('carries offline into the query vocabulary (absence = offline)', () => {
    expect(presenceRowFromEvent(event('offline'), 7)).toEqual({
      user_id: 'alice',
      state: 'online',
      game_id: null,
      last_seen: 7,
    });
  });
});

describe('backoffMs', () => {
  it('doubles from one second', () => {
    expect(backoffMs(0)).toBe(1000);
    expect(backoffMs(1)).toBe(2000);
    expect(backoffMs(2)).toBe(4000);
    expect(backoffMs(3)).toBe(8000);
  });

  it('caps at 30 seconds', () => {
    expect(backoffMs(5)).toBe(RECONNECT_CAP_MS);
    expect(backoffMs(5)).toBe(30000);
    expect(backoffMs(50)).toBe(30000);
  });

  it('treats negative and non-integer attempts as zero', () => {
    expect(backoffMs(-3)).toBe(1000);
    expect(backoffMs(1.7)).toBe(2000);
  });
});

describe('sessionWsUrl', () => {
  const original = process.env;

  afterEach(() => {
    process.env = original;
  });

  it('reads NEXT_PUBLIC_POKOX_WS_URL', () => {
    process.env = { ...original, NEXT_PUBLIC_POKOX_WS_URL: 'wss://host.example/ws ' };
    expect(sessionWsUrl()).toBe('wss://host.example/ws');
  });

  it('is null when unconfigured', () => {
    process.env = { ...original };
    delete process.env.NEXT_PUBLIC_POKOX_WS_URL;
    expect(sessionWsUrl()).toBeNull();
  });
});

// ---- the client (socket-fake driven) ---------------------------------------

interface FakeSocket {
  sent: string[];
  handlers: { onOpen?: () => void; onMessage?: (d: string) => void; onClose?: () => void };
  close: () => void;
}

function fakeFactory() {
  const sockets: FakeSocket[] = [];
  const factory = () => {
    const socket: FakeSocket = {
      sent: [],
      handlers: {},
      close: () => {
        socket.handlers.onClose?.();
      },
    };
    sockets.push(socket);
    return {
      send: (data: string) => socket.sent.push(data),
      close: () => socket.close(),
      setHandlers: (h: FakeSocket['handlers']) => {
        socket.handlers = { ...socket.handlers, ...h };
      },
    };
  };
  return { sockets, factory };
}

const instantBackoff = () => 0;

function makeClient(factory: () => unknown, onChat?: (u: string, t: string) => void) {
  return new SessionWsClient('wss://host.example/ws', async () => 'alice', {
    socketFactory: factory as never,
    backoffSchedule: instantBackoff,
    onChat,
  });
}

describe('SessionWsClient', () => {
  it('signs in, then watches, then relays chat', async () => {
    const { sockets, factory } = fakeFactory();
    const chats: Array<[string, string]> = [];
    const client = makeClient(factory, (u, t) => chats.push([u, t]));

    client.start();
    await vi.waitFor(() => expect(sockets.length).toBe(1));
    sockets[0].handlers.onOpen?.();
    expect(sockets[0].sent).toEqual(['SIGNIN alice']); // WATCH waits for the OK

    sockets[0].handlers.onMessage?.('OK SIGNIN u-000000000001');
    expect(sockets[0].sent).toEqual(['SIGNIN alice', 'WATCH']);
    expect(client.uid).toBe('u-000000000001'); // the host-minted uid

    sockets[0].handlers.onMessage?.('OK WATCH');
    expect(client.status).toBe('live');

    sockets[0].handlers.onMessage?.('CHAT u-000000000002 hello');
    expect(chats).toEqual([['u-000000000002', 'hello']]);
  });

  it('resends SIGNIN then WATCH on reconnect', async () => {
    const { sockets, factory } = fakeFactory();
    const client = makeClient(factory);

    client.start();
    await vi.waitFor(() => expect(sockets.length).toBe(1));
    sockets[0].handlers.onOpen?.();
    sockets[0].handlers.onMessage?.('OK SIGNIN u-000000000001');
    sockets[0].handlers.onMessage?.('OK WATCH');
    expect(client.status).toBe('live');

    sockets[0].close(); // drop the socket
    expect(client.status).toBe('backoff');

    await vi.waitFor(() => expect(sockets.length).toBe(2));
    sockets[1].handlers.onOpen?.();
    expect(sockets[1].sent).toEqual(['SIGNIN alice']); // same pair again
    sockets[1].handlers.onMessage?.('OK SIGNIN u-000000000001');
    expect(sockets[1].sent).toEqual(['SIGNIN alice', 'WATCH']);
    sockets[1].handlers.onMessage?.('OK WATCH');
    expect(client.status).toBe('live');
  });

  it('refuses chat while not live and bounds the text', async () => {
    const { sockets, factory } = fakeFactory();
    const client = makeClient(factory);
    expect(client.sendChat('too early')).toBe(false);

    client.start();
    await vi.waitFor(() => expect(sockets.length).toBe(1));
    sockets[0].handlers.onOpen?.();
    expect(client.sendChat('signed in but not watching')).toBe(false);
    sockets[0].handlers.onMessage?.('OK SIGNIN u-000000000001');
    expect(client.sendChat('watch pending')).toBe(false);
    sockets[0].handlers.onMessage?.('OK WATCH');
    expect(client.sendChat('hello')).toBe(true);
    expect(sockets[0].sent[sockets[0].sent.length - 1]).toBe('CHAT hello');

    expect(client.sendChat('')).toBe(false);
    expect(client.sendChat('x'.repeat(257))).toBe(false);
  });
});

describe('SharedSessionWs', () => {
  it('fans chat out to every subscriber', async () => {
    const { sockets, factory } = fakeFactory();
    const seenA: string[] = [];
    const seenB: string[] = [];
    const shared = new SharedSessionWs('wss://host.example/ws', async () => 'alice', {
      socketFactory: factory as never,
      backoffSchedule: instantBackoff,
    });
    shared.subscribe({ onChat: (_u, t) => seenA.push(t) });
    shared.subscribe({ onChat: (_u, t) => seenB.push(t) });

    await vi.waitFor(() => expect(sockets.length).toBe(1));
    sockets[0].handlers.onOpen?.();
    sockets[0].handlers.onMessage?.('OK SIGNIN u-000000000001');
    sockets[0].handlers.onMessage?.('OK WATCH');
    sockets[0].handlers.onMessage?.('CHAT u-000000000002 hi both');
    expect(seenA).toEqual(['hi both']);
    expect(seenB).toEqual(['hi both']);
  });

  it('publishes pokox-state-changed on PRESENCE events', async () => {
    const { sockets, factory } = fakeFactory();
    const events: Array<Extract<ReturnType<typeof parseServerLine>, { kind: 'presence' }>> = [];
    const dispatched: string[] = [];
    const fakeWindow = {
      dispatchEvent: (e: Event) => {
        dispatched.push(e.type);
        return true;
      },
    };
    const originalWindow = globalThis.window;
    (globalThis as { window?: unknown }).window = fakeWindow;

    const shared = new SharedSessionWs('wss://host.example/ws', async () => 'alice', {
      socketFactory: factory as never,
      backoffSchedule: instantBackoff,
    });
    shared.subscribe({ onPresence: (e) => events.push(e) });

    try {
      await vi.waitFor(() => expect(sockets.length).toBe(1));
      sockets[0].handlers.onOpen?.();
      sockets[0].handlers.onMessage?.('OK SIGNIN u-000000000001');
      sockets[0].handlers.onMessage?.('OK WATCH');
      sockets[0].handlers.onMessage?.('PRESENCE u-000000000002 in-game poko-arena');
      expect(events).toHaveLength(1);
      expect(events[0].userId).toBe('u-000000000002');
      expect(dispatched).toEqual(['pokox-state-changed']);
    } finally {
      (globalThis as { window?: unknown }).window = originalWindow;
    }
  });

  it('is a singleton per tab via getSharedSessionWs', () => {
    const a = getSharedSessionWs('wss://host.example/ws', async () => 'a');
    const b = getSharedSessionWs('wss://host.example/ws', async () => 'b');
    expect(a).toBe(b);
  });
});
