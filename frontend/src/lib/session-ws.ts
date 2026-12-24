// Pure helpers for the browser session WebSocket (OD-4 P3 D3).
// The wire vocabulary is the host's text control plane: uppercase verbs,
// `OK/ERR` replies, host-side attribution. Everything testable lives here;
// the socket itself stays in the component-level client below.

export type PresenceState = 'online' | 'in-game' | 'offline';

/** One parsed inbound line of the text control plane. */
export type ServerEvent =
  | { kind: 'reply'; ok: true; verb: string; args: string[] }
  | { kind: 'error'; reason: string }
  | { kind: 'chat'; uid: string; text: string }
  | { kind: 'presence'; userId: string; state: PresenceState; gameId: string | null };

// ---- encode (client -> host) ---------------------------------------------

export function encodeSignin(uid: string): string {
  return `SIGNIN ${uid}`;
}

/** Opt in to CHAT/PRESENCE fan-out. Must follow a successful SIGNIN. */
export function encodeWatch(): string {
  return 'WATCH';
}

/** Chat is rest-of-line after the verb; the host bounds it at 256 chars. */
export const MAX_CHAT_CHARS = 256;

export function encodeChat(text: string): string {
  return `CHAT ${text}`;
}

export function encodePing(): string {
  return 'PING';
}

// ---- parse (host -> client) -----------------------------------------------

/**
 * Parses one datagram-sized text line. Returns null for empty or
 * unrecognizable input - the client never acts on a line it cannot type.
 */
export function parseServerLine(line: string): ServerEvent | null {
  const trimmed = line.trim();
  if (trimmed.length === 0) return null;
  const sp = trimmed.indexOf(' ');
  const verb = sp === -1 ? trimmed : trimmed.slice(0, sp);
  const rest = sp === -1 ? '' : trimmed.slice(sp + 1);

  if (verb === 'CHAT') {
    const msgSp = rest.indexOf(' ');
    if (msgSp === -1) return null; // CHAT <uid> <text> - text is required
    return { kind: 'chat', uid: rest.slice(0, msgSp), text: rest.slice(msgSp + 1) };
  }

  if (verb === 'PRESENCE') {
    const parts = rest.split(' ');
    const userId = parts[0] ?? '';
    const state = parts[1] ?? '';
    if (!userId || (state !== 'online' && state !== 'in-game' && state !== 'offline')) return null;
    const gameId = state === 'in-game' && parts.length >= 3 ? parts.slice(2).join(' ') : null;
    return { kind: 'presence', userId, state, gameId };
  }

  if (verb === 'OK') {
    const parts = rest.split(' ');
    return { kind: 'reply', ok: true, verb: parts[0] ?? '', args: parts.slice(1) };
  }

  if (verb === 'ERR') {
    return { kind: 'error', reason: rest };
  }

  return null;
}

// ---- presence mapping ------------------------------------------------------

/**
 * Converts a PRESENCE event into the worker presence row shape, so the
 * existing mapFriendPresence (D2) stays the single mapping to FriendEntry.
 */
export function presenceRowFromEvent(
  event: Extract<ServerEvent, { kind: 'presence' }>,
  lastSeen: number,
): { user_id: string; state: 'online' | 'in-game'; game_id: string | null; last_seen: number } {
  // offline never reaches the browser as a row: mapFriendPresence treats a
  // missing row as offline, which is the same vocabulary.
  const state = event.state === 'in-game' ? 'in-game' : 'online';
  return { user_id: event.userId, state, game_id: event.gameId, last_seen: lastSeen };
}

// ---- reconnect schedule ----------------------------------------------------

export const RECONNECT_BASE_MS = 1000;
export const RECONNECT_CAP_MS = 30000;

/** Exponential backoff with a 30 s cap: 1s, 2s, 4s, 8s, ... 30s, 30s, ... */
export function backoffMs(attempt: number): number {
  const safe = Number.isFinite(attempt) ? Math.max(0, Math.floor(attempt)) : 0;
  return Math.min(RECONNECT_CAP_MS, RECONNECT_BASE_MS * 2 ** safe);
}

/** Reads the browser-visible host endpoint; null means not configured. */
export function sessionWsUrl(): string | null {
  // Read literally so Next.js can statically inline the NEXT_PUBLIC_ value
  // into the client bundle (a default-parameter indirection defeats it).
  return normalizeWsUrl(process.env.NEXT_PUBLIC_POKOX_WS_URL);
}

/** Trailing-slash trim + empty-to-null; exported for tests. */
export function normalizeWsUrl(raw: string | undefined): string | null {
  const url = raw?.trim();
  return url ? url.replace(/\/+$/, '') : null;
}

// ---- the client (thin, socket-carrying) ------------------------------------

export type SessionWsStatus = 'idle' | 'connecting' | 'live' | 'backoff';

export interface SessionWsHandlers {
  onChat?: (uid: string, text: string) => void;
  onPresence?: (event: Extract<ServerEvent, { kind: 'presence' }>) => void;
  onStatus?: (status: SessionWsStatus) => void;
  /** Test override for the reconnect delay; production uses backoffMs. */
  backoffSchedule?: (attempt: number) => number;
  /** Present only in tests; production uses browser WebSocket. */
  socketFactory?: (url: string) => {
    send: (data: string) => void;
    close: () => void;
    setHandlers: (h: SocketHandlers) => void;
  };
}

export interface SocketHandlers {
  onOpen?: () => void;
  onMessage?: (data: string) => void;
  onClose?: () => void;
}

/**
 * Owns one signed-in, WATCHing connection: SIGNIN, then WATCH on the OK,
 * and on every reconnect the same pair again (a fresh socket is unsigned
 * and unsubscribed). Chat sends are guarded on the live state so a message
 * typed mid-reconnect fails visibly instead of vanishing.
 */
export class SessionWsClient {
  private socket: { send: (data: string) => void; close: () => void } | null = null;
  private attempt = 0;
  private timer: ReturnType<typeof setTimeout> | null = null;
  private username = '';
  private myUid = '';
  private closed = false;
  private _status: SessionWsStatus = 'idle';

  constructor(
    private readonly url: string,
    private readonly fetchUsername: () => Promise<string>,
    private readonly handlers: SessionWsHandlers = {},
  ) {}

  get status(): SessionWsStatus {
    return this._status;
  }

  /** The uid the host assigned at SIGNIN; empty before the OK arrives. */
  get uid(): string {
    return this.myUid;
  }

  private setStatus(status: SessionWsStatus): void {
    this._status = status;
    this.handlers.onStatus?.(status);
  }

  start(): void {
    if (this.closed || this.socket || this.timer) return;
    this.setStatus('connecting');
    this.fetchUsername()
      .then((username) => {
        if (this.closed || !username) {
          this.setStatus('idle');
          return;
        }
        this.username = username;
        this.connect();
      })
      .catch(() => this.setStatus('idle'));
  }

  private connect(): void {
    if (this.closed) return;
    this.setStatus('connecting');
    const open = () => {
      // Sign-in first, always; WATCH only after its OK (the host rejects a
      // pre-signin WATCH). Resends ride the same path after a reconnect.
      this.send(encodeSignin(this.username));
    };
    if (this.handlers.socketFactory) {
      const socket = this.handlers.socketFactory(this.url);
      this.socket = socket;
      socket.setHandlers({
        onOpen: open,
        onMessage: (data) => this.onLine(data),
        onClose: () => this.scheduleReconnect(),
      });
    } else if (typeof WebSocket !== 'undefined') {
      // The host speaks binary frames only (NET-07): client payloads are
      // masked UTF-8 bytes, replies come back as binary frames.
      const ws = new WebSocket(this.url);
      ws.binaryType = 'arraybuffer';
      const decoder = new TextDecoder();
      this.socket = {
        send: (t) => ws.send(new TextEncoder().encode(t)),
        close: () => ws.close(),
      };
      ws.onopen = open;
      ws.onmessage = (event) =>
        this.onLine(typeof event.data === 'string' ? event.data : decoder.decode(event.data));
      ws.onclose = () => this.scheduleReconnect();
    } else {
      this.setStatus('idle');
      return;
    }
  }

  private send(text: string): void {
    this.socket?.send(text);
  }

  private onLine(line: string): void {
    const event = parseServerLine(line);
    if (!event) return;
    if (event.kind === 'reply' && event.ok && event.verb === 'SIGNIN') {
      // The host mints the uid (u-000000000001-style), so own-message
      // detection must key off what SIGNIN returned, not the username.
      this.myUid = event.args[0] ?? '';
      this.send(encodeWatch());
      return;
    }
    if (event.kind === 'reply' && event.ok && event.verb === 'WATCH') {
      this.attempt = 0; // fully re-established
      this.setStatus('live');
      return;
    }
    if (event.kind === 'chat') {
      this.handlers.onChat?.(event.uid, event.text);
      return;
    }
    if (event.kind === 'presence') {
      this.handlers.onPresence?.(event);
    }
  }

  private scheduleReconnect(): void {
    this.socket = null;
    if (this.closed) return;
    this.setStatus('backoff');
    const delay = this.handlers.backoffSchedule
      ? this.handlers.backoffSchedule(this.attempt)
      : backoffMs(this.attempt);
    this.attempt += 1;
    this.timer = setTimeout(() => {
      this.timer = null;
      this.connect();
    }, delay);
  }

  /**
   * Sends one chat message; false means the channel is not live (or the
   * text is empty/over-length), so the panel can show the refusal
   * instead of letting the message vanish.
   */
  sendChat(text: string): boolean {
    const trimmed = text.trim();
    if (!this.socket || this._status !== 'live') return false;
    if (trimmed.length === 0 || trimmed.length > MAX_CHAT_CHARS) return false;
    this.socket.send(encodeChat(trimmed));
    return true;
  }

  stop(): void {
    this.closed = true;
    if (this.timer) clearTimeout(this.timer);
    this.timer = null;
    this.socket?.close();
    this.socket = null;
    this.setStatus('idle');
  }
}

// ---- the shared client (multi-subscriber) ----------------------------------

/** Component-facing callbacks; connection internals are fixed at construction. */
export interface SharedSessionHandlers {
  onChat?: (uid: string, text: string) => void;
  onPresence?: (event: Extract<ServerEvent, { kind: 'presence' }>) => void;
  onStatus?: (status: SessionWsStatus) => void;
}

/**
 * One shared connection per browser tab. Subscribers attach handlers;
 * PRESENCE events always republish the existing `pokox-state-changed`
 * window event, so FriendsRow and the rest of the portal refresh in real
 * time with zero new refresh machinery.
 */
export class SharedSessionWs {
  private client: SessionWsClient | null = null;
  private subscribers = new Set<SharedSessionHandlers>();

  constructor(
    private readonly url: string,
    private readonly fetchUsername: () => Promise<string>,
    /** Connection internals: socketFactory/backoffSchedule in tests. */
    private readonly connection: Pick<SessionWsHandlers, 'socketFactory' | 'backoffSchedule'> = {},
  ) {}

  /** Attaches handlers; returns a disposer. Starts the client lazily. */
  subscribe(handlers: SharedSessionHandlers): () => void {
    this.subscribers.add(handlers);
    if (!this.client) {
      this.client = new SessionWsClient(this.url, this.fetchUsername, {
        socketFactory: this.connection.socketFactory,
        backoffSchedule: this.connection.backoffSchedule,
        onChat: (uid, text) => this.subscribers.forEach((s) => s.onChat?.(uid, text)),
        onPresence: (event) => {
          this.subscribers.forEach((s) => s.onPresence?.(event));
          if (typeof window !== 'undefined') window.dispatchEvent(new Event('pokox-state-changed'));
        },
        onStatus: (status) => this.subscribers.forEach((s) => s.onStatus?.(status)),
      });
      this.client.start();
    }
    return () => {
      this.subscribers.delete(handlers);
    };
  }

  /** Forwards a chat message to the shared connection; false = not live. */
  sendChat(text: string): boolean {
    return this.client?.sendChat(text) ?? false;
  }

  /** The uid the host assigned to this connection's SIGNIN; '' before then. */
  get uid(): string {
    return this.client?.uid ?? '';
  }
}

/**
 * One shared connection per browser tab: GameChatPanel subscribes for
 * chat, FriendsRow (and anything else) refreshes off the
 * pokox-state-changed window event the client publishes on every
 * PRESENCE push.
 */
export function getSharedSessionWs(
  url: string,
  fetchUsername: () => Promise<string>,
  connection: Pick<SessionWsHandlers, 'socketFactory' | 'backoffSchedule'> = {},
): SharedSessionWs {
  const key = '__pokoxSharedSessionWs';
  const store = globalThis as Record<string, unknown>;
  const existing = store[key];
  if (existing instanceof SharedSessionWs) return existing;
  const shared = new SharedSessionWs(url, fetchUsername, connection);
  store[key] = shared;
  return shared;
}
