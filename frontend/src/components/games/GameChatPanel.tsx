'use client';

import { useCallback, useEffect, useRef, useState } from 'react';
import { applyNotice, applyRemote, type ChatMessage } from '@/lib/chat';
import { getSharedSessionWs, sessionWsUrl } from '@/lib/session-ws';

/**
 * OD-8 D1: the panel rides the live host channel AND loads persisted history.
 * On mount (and again when the WS turns live) it fetches the lobby's last 50
 * stored messages from /api/games/[word]/chat and renders them before the
 * live feed continues. Sends still go to the host first; persistence happens
 * when the sender's own client observes the host's relay echo (the host's
 * confirmation the message was accepted), posting it to the history route,
 * where the server attributes authorship from the portal session. System
 * notices stay session-local — they are never persisted.
 *
 * Authorship is the host's attribution: own uid (the one SIGNIN returned)
 * renders as You, everything else as the raw uid. There is no optimistic
 * echo - the relay lands within one tick - and a send refusal surfaces as a
 * system notice instead of a vanishing message. The presence label is the
 * connection's real state.
 */
export function GameChatPanel({ gameTitle, gameWord }: { gameTitle: string; gameWord: string }) {
  const [messages, setMessages] = useState<ChatMessage[]>([]);
  const [draft, setDraft] = useState('');
  const [status, setStatus] = useState<'idle' | 'connecting' | 'live' | 'backoff'>('idle');
  const clientRef = useRef<ReturnType<typeof getSharedSessionWs> | null>(null);
  const list = useRef<HTMLDivElement>(null);

  const fetchUsername = useCallback(
    () =>
      fetch('/api/auth/session', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ authenticated?: boolean; user?: { username?: string } | null }>)
        .then((data) => (data.authenticated && data.user?.username ? data.user.username : '')),
    [],
  );

  useEffect(() => {
    const url = sessionWsUrl();
    if (!url) return;
    const shared = getSharedSessionWs(url, fetchUsername);
    clientRef.current = shared;
    const dispose = shared.subscribe({
      onStatus: setStatus,
      onChat: (uid, text) =>
        // myUid is read at event time from the client, so a relay that
        // lands before the component re-renders is still labelled right.
        setMessages((current) => applyRemote(current, uid, text, shared.uid)),
    });
    return dispose;
  }, [fetchUsername]);

  // OD-8 D1: load persisted history on mount and refresh when the live
  // channel turns live (covers the reconnect case without duplicating the
  // live feed - live relays always append after the fetch resolves).
  useEffect(() => {
    let cancelled = false;
    fetch(`/api/games/${encodeURIComponent(gameWord)}/chat`, { cache: 'no-store' })
      .then((r) => (r.ok ? (r.json() as Promise<{ messages?: Array<{ id: string; authorUid: string; authorUsername: string | null; body: string; createdAt: string }> }>) : { messages: [] }))
      .then((data) => {
        const rows = data.messages;
        if (cancelled || !Array.isArray(rows)) return;
        const shared = clientRef.current;
        const myUid = shared?.uid ?? '';
        setMessages((current) => {
          // Dedupe by text: a row already appended by the live relay (under
          // either its raw uid or You) must not appear twice when the fetch
          // resolves after sign-in and re-renders own rows as You.
          const known = new Set(current.map((m) => m.text));
          const stored = rows
            .filter((row) => !known.has(row.body))
            .map<ChatMessage>((row) => ({
              id: `h${row.id}`,
              author: row.authorUid === myUid ? 'You' : row.authorUsername ?? row.authorUid,
              text: row.body,
              at: row.createdAt,
            }));
          return [...stored, ...current];
        });
      })
      .catch(() => {
        // History is a nicety on top of the live channel; a failed fetch
        // leaves the live feed untouched.
      });
    return () => {
      cancelled = true;
    };
  }, [gameWord, status === 'live']);

  // OD-8 D1: when this client's own relay echo lands, persist it server-side.
  // The host's echo is the acceptance signal - refused sends are never
  // stored. The POST is fire-and-forget; a failure only means the message
  // lives on in the live feed, not in history. The subscription is disposed
  // and re-created on status changes, so no echo is observed twice.
  useEffect(() => {
    const shared = clientRef.current;
    if (!shared) return;
    return shared.subscribe({
      onChat: (uid, text) => {
        if (uid !== shared.uid) return;
        void fetch(`/api/games/${encodeURIComponent(gameWord)}/chat`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ uid: shared.uid, text }),
        }).catch(() => {});
      },
    });
  }, [gameWord, status === 'live']);

  useEffect(() => {
    list.current?.scrollTo({ top: list.current.scrollHeight });
  }, [messages]);

  const send = useCallback(() => {
    const text = draft.trim();
    if (text.length === 0) return;
    setDraft('');
    const client = clientRef.current;
    if (!client || !client.sendChat(text)) {
      setMessages((current) => applyNotice(current, 'Chat is not connected yet - try again in a moment.'));
    }
  }, [draft]);

  const live = status === 'live';

  return (
    <div className="chat-panel" aria-label={`${gameTitle} chat`}>
      <div className="chat-head">
        <h3>Chat</h3>
        <span className="chat-presence">{live ? 'Live' : status === 'backoff' ? 'Reconnecting…' : status === 'connecting' ? 'Connecting…' : 'Offline'}</span>
      </div>
      <div className="chat-list" ref={list}>
        {messages.map((message) =>
          message.author === 'system' ? (
            <p key={message.id} className="chat-system">{message.text}</p>
          ) : (
            <div key={message.id} className={`chat-msg ${message.author === 'You' ? 'mine' : ''}`}>
              <span className="chat-author">{message.author}</span>
              <p>{message.text}</p>
            </div>
          ),
        )}
      </div>
      <form
        className="chat-input"
        onSubmit={(event) => {
          event.preventDefault();
          send();
        }}
      >
        <input
          value={draft}
          onChange={(event) => setDraft(event.target.value)}
          placeholder={live ? 'Say something…' : 'Connecting to chat…'}
          aria-label="Chat message"
          maxLength={256}
        />
        <button
          type="submit"
          className="poko-btn poko-btn-blue"
          disabled={draft.trim().length === 0 || !live}
        >
          Send
        </button>
      </form>
    </div>
  );
}
