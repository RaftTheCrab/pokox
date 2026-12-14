'use client';

import { useEffect, useRef, useState } from 'react';
import { applySend, seedMessages, type ChatMessage } from '@/lib/chat';

/**
 * OD-1 D3: chat panel for the game-detail hero.
 * Presentational + client state. The data source is a seam: when a real
 * chat channel exists, resolveDataSource can return it; today the
 * simulated feed is the only source (catalog has playing: null).
 */
export function GameChatPanel({ gameTitle }: { gameTitle: string }) {
  const [messages, setMessages] = useState<ChatMessage[]>([]);
  const [draft, setDraft] = useState('');
  const list = useRef<HTMLDivElement>(null);

  useEffect(() => {
    setMessages(seedMessages(gameTitle));
  }, [gameTitle]);

  useEffect(() => {
    list.current?.scrollTo({ top: list.current.scrollHeight });
  }, [messages]);

  const send = () => {
    setMessages((current) => applySend(current, draft));
    setDraft('');
  };

  return (
    <div className="chat-panel" aria-label={`${gameTitle} chat`}>
      <div className="chat-head">
        <h3>Chat</h3>
        <span className="chat-presence">Not live yet</span>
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
          placeholder="Say something…"
          aria-label="Chat message"
          maxLength={500}
        />
        <button type="submit" className="poko-btn poko-btn-blue" disabled={draft.trim().length === 0}>
          Send
        </button>
      </form>
    </div>
  );
}
