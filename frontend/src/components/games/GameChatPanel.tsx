'use client';

import { useCallback, useEffect, useRef, useState } from 'react';
import { applyNotice, applyRemote, type ChatMessage } from '@/lib/chat';
import { getSharedSessionWs, sessionWsUrl } from '@/lib/session-ws';

/**
 * OD-4 P3 D3: the panel rides the live host channel. Send is a CHAT verb on
 * the session WebSocket; incoming CHAT events append in the existing render
 * shape. Authorship is the host's attribution: own uid (the one SIGNIN
 * returned) renders as You, everything else as the raw uid. There is no
 * optimistic echo - the relay lands within one tick - and a send refusal
 * surfaces as a system notice instead of a vanishing message. The presence
 * label is the connection's real state; 'Not live yet' is gone.
 */
export function GameChatPanel({ gameTitle }: { gameTitle: string }) {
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
