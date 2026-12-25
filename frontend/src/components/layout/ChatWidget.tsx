'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useCallback, useEffect, useRef, useState } from 'react';
import { useSession } from '@/components/auth/SessionProvider';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { WriteBatchQueue } from '@/lib/client/write-batch';
import type { DirectMessage } from '@/app/api/player/messages/route';
import type { AvatarColors } from '@/lib/player/avatar';
import { isLegalRoute } from '@/lib/legal/routes';

interface FriendItem {
  username: string;
  status?: 'online' | 'playing' | 'offline';
  avatarColors?: AvatarColors;
}

function formatShortDate(iso: string): string {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return '';
  const today = new Date();
  if (d.toDateString() === today.toDateString()) {
    return d.toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' });
  }
  return d.toLocaleDateString(undefined, { month: 'short', day: 'numeric' });
}

export function ChatWidget() {
  const pathname = usePathname();
  const session = useSession();
  const [open, setOpen] = useState(false);
  const authenticated = session.authenticated;
  const me = session.username;
  const [friends, setFriends] = useState<FriendItem[]>([]);
  const [messages, setMessages] = useState<DirectMessage[]>([]);
  const [unreadCount, setUnreadCount] = useState(0);
  const [search, setSearch] = useState('');
  const [activePeer, setActivePeer] = useState<string | null>(null);
  const [draft, setDraft] = useState('');
  const [composeOpen, setComposeOpen] = useState(false);
  const [newRecipient, setNewRecipient] = useState('');
  const [sendError, setSendError] = useState<string | null>(null);
  const [sending, setSending] = useState(false);
  const scrollRef = useRef<HTMLDivElement | null>(null);
  const readReceiptQueueRef = useRef<WriteBatchQueue<string> | null>(null);

  useEffect(() => {
    const queue = new WriteBatchQueue<string>({
      maxBatchSize: 5,
      flushDelayMs: 1200,
      send: (peers) => {
        const unique = [...new Set(peers.map((p) => p.trim()).filter(Boolean))];
        for (const peer of unique) {
          fetch('/api/player/messages', {
            method: 'PATCH',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ with: peer }),
          })
            .then((r) => r.json() as Promise<{ unreadCount?: number }>)
            .then((data) => {
              if (typeof data.unreadCount === 'number') setUnreadCount(data.unreadCount);
            })
            .catch(() => {});
        }
      },
      sendBeacon: (peers) => {
        if (typeof navigator === 'undefined' || !navigator.sendBeacon) return;
        const unique = [...new Set(peers.map((p) => p.trim()).filter(Boolean))];
        for (const peer of unique) {
          const blob = new Blob([JSON.stringify({ with: peer })], { type: 'application/json' });
          navigator.sendBeacon('/api/player/messages', blob);
        }
      },
    });
    readReceiptQueueRef.current = queue;
    const onHide = () => queue.flushBeacon();
    window.addEventListener('pagehide', onHide);
    return () => {
      window.removeEventListener('pagehide', onHide);
      queue.flush();
      readReceiptQueueRef.current = null;
    };
  }, []);

  const loadData = useCallback(() => {
    if (!session.authenticated) {
      setFriends([]);
      setMessages([]);
      setUnreadCount(0);
      return;
    }
    Promise.all([
      fetch('/api/player/social', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ authenticated?: boolean; friends?: FriendItem[] }>)
        .catch(() => ({ authenticated: false, friends: [] })),
      fetch('/api/player/messages', { cache: 'no-store' })
        .then(
          (r) =>
            r.json() as Promise<{
              authenticated?: boolean;
              username?: string;
              messages?: DirectMessage[];
              unreadCount?: number;
            }>,
        )
        .catch(() => ({ authenticated: false, username: undefined, messages: [], unreadCount: 0 })),
    ]).then(([socialData, msgData]) => {
      setFriends(Array.isArray(socialData.friends) ? socialData.friends : []);
      setMessages(Array.isArray(msgData.messages) ? msgData.messages : []);
      setUnreadCount(typeof msgData.unreadCount === 'number' ? msgData.unreadCount : 0);
    });
  }, [session.authenticated]);

  useEffect(() => {
    setUnreadCount(session.unreadMessages);
  }, [session.unreadMessages]);

  useEffect(() => {
    if (pathname === '/login' || pathname.startsWith('/app/studio') || isLegalRoute(pathname)) return;
    if (!session.authenticated || !open) return;
    loadData();
    window.addEventListener('pokox-state-changed', loadData);
    return () => window.removeEventListener('pokox-state-changed', loadData);
  }, [pathname, session.authenticated, open, loadData]);

  useEffect(() => {
    if (activePeer && scrollRef.current) {
      scrollRef.current.scrollTop = scrollRef.current.scrollHeight;
    }
  }, [activePeer, messages.length, open]);

  if (pathname === '/login' || pathname.startsWith('/app/studio') || isLegalRoute(pathname)) {
    return null;
  }

  function openConversation(peer: string) {
    setComposeOpen(false);
    setActivePeer(peer);
    setSendError(null);
    readReceiptQueueRef.current?.enqueue(peer);
  }

  async function handleSend(e: React.FormEvent) {
    e.preventDefault();
    if (!activePeer || !draft.trim() || sending) return;
    setSending(true);
    setSendError(null);
    try {
      const res = await fetch('/api/player/messages', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ to: activePeer, body: draft.trim() }),
      });
      const data = (await res.json()) as { error?: string; messages?: DirectMessage[]; unreadCount?: number };
      if (!res.ok) {
        setSendError(data.error ?? 'Could not send message.');
        return;
      }
      if (Array.isArray(data.messages)) setMessages(data.messages);
      if (typeof data.unreadCount === 'number') setUnreadCount(data.unreadCount);
      setDraft('');
    } catch {
      setSendError('Network error.');
    } finally {
      setSending(false);
    }
  }

  const friendMap = new Map<string, FriendItem>();
  const peerNames = new Set<string>();
  for (const f of friends) {
    peerNames.add(f.username);
    friendMap.set(f.username.toLowerCase(), f);
  }
  for (const m of messages) {
    if (me && m.from.toLowerCase() !== me.toLowerCase()) peerNames.add(m.from);
    if (me && m.to.toLowerCase() !== me.toLowerCase()) peerNames.add(m.to);
  }

  const q = search.trim().toLowerCase();
  const visiblePeers = [...peerNames]
    .filter((name) => !q || name.toLowerCase().includes(q))
    .map((name) => {
      const thread = messages.filter(
        (m) =>
          (me && m.from.toLowerCase() === name.toLowerCase() && m.to.toLowerCase() === me.toLowerCase()) ||
          (me && m.from.toLowerCase() === me.toLowerCase() && m.to.toLowerCase() === name.toLowerCase()),
      );
      const last = thread[thread.length - 1] ?? null;
      const unread = thread.filter(
        (m) => me && m.to.toLowerCase() === me.toLowerCase() && !m.read,
      ).length;
      const f = friendMap.get(name.toLowerCase());
      return { name, last, unread, status: f?.status, avatarColors: f?.avatarColors };
    })
    .sort((a, b) => (b.last?.at ?? '').localeCompare(a.last?.at ?? ''));

  const activeThread = activePeer
    ? messages.filter(
        (m) =>
          (me && m.from.toLowerCase() === activePeer.toLowerCase() && m.to.toLowerCase() === me.toLowerCase()) ||
          (me && m.from.toLowerCase() === me.toLowerCase() && m.to.toLowerCase() === activePeer.toLowerCase()),
      )
    : [];

  return (
    <div
      className="poko-chat-dock"
      data-open={open ? '1' : '0'}
      style={{
        flexDirection: 'column',
        borderTopLeftRadius: 10,
        borderTopRightRadius: 10,
        background: 'var(--poko-surface)',
        border: '1px solid var(--poko-border)',
        borderBottom: 0,
        boxShadow: open ? '0 -10px 32px rgba(0, 0, 0, 0.48)' : '0 -2px 12px rgba(0, 0, 0, 0.25)',
        transition: 'box-shadow 220ms cubic-bezier(0.22, 1, 0.36, 1)',
        overflow: 'hidden',
      }}
    >
      {/* Header bar */}
      <div
        style={{
          height: 44,
          padding: '0 0.85rem',
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          background: 'var(--poko-surface-elevated)',
          borderBottom: open ? '1px solid var(--poko-border-muted)' : 0,
        }}
      >
        <button
          type="button"
          onClick={() => {
            setOpen((v) => !v);
            if (!open) loadData();
          }}
          style={{
            flex: 1,
            minWidth: 0,
            height: '100%',
            display: 'inline-flex',
            alignItems: 'center',
            gap: '0.45rem',
            background: 'transparent',
            border: 0,
            padding: 0,
            color: 'var(--poko-text)',
            fontSize: '0.88rem',
            fontWeight: 700,
            cursor: 'pointer',
            textAlign: 'left',
          }}
        >
          {(activePeer || composeOpen) && open && (
            <span
              role="button"
              tabIndex={0}
              aria-label="Back to conversations"
              onClick={(e) => {
                e.stopPropagation();
                setActivePeer(null);
                setComposeOpen(false);
              }}
              onKeyDown={(e) => {
                if (e.key === 'Enter') {
                  e.stopPropagation();
                  setActivePeer(null);
                  setComposeOpen(false);
                }
              }}
              style={{ color: 'var(--poko-text-muted)', paddingRight: 4, fontSize: '1.15rem', lineHeight: 1 }}
            >
              ‹
            </span>
          )}
          <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
            {open && composeOpen ? 'New Chat' : open && activePeer ? activePeer : 'Chat'}
          </span>
          {!open && unreadCount > 0 && (
            <span
              style={{
                minWidth: 18,
                height: 18,
                padding: '0 5px',
                borderRadius: 999,
                background: 'var(--poko-blue)',
                color: '#fff',
                fontSize: '0.68rem',
                fontWeight: 700,
                display: 'inline-flex',
                alignItems: 'center',
                justifyContent: 'center',
              }}
            >
              {unreadCount}
            </span>
          )}
        </button>

        <button
          type="button"
          aria-label="New chat"
          title="New chat"
          onClick={() => {
            if (!open) {
              setOpen(true);
              loadData();
            }
            setActivePeer(null);
            setComposeOpen((v) => !v);
          }}
          style={{
            width: 30,
            height: 30,
            borderRadius: 8,
            border: 0,
            background: composeOpen && open ? 'var(--poko-btn-secondary)' : 'transparent',
            color: 'var(--poko-text-muted)',
            display: 'inline-flex',
            alignItems: 'center',
            justifyContent: 'center',
            cursor: 'pointer',
            flexShrink: 0,
          }}
        >
          <svg
            width={16}
            height={16}
            viewBox="0 0 24 24"
            fill="none"
            stroke="currentColor"
            strokeWidth={1.9}
            strokeLinecap="round"
            strokeLinejoin="round"
            aria-hidden="true"
          >
            <path d="M12 20h9" />
            <path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4Z" />
          </svg>
        </button>
      </div>

      <div
        className="poko-chat-body"
        data-open={open ? '1' : '0'}
        aria-hidden={!open}
      >
        <div style={{ height: 400, display: 'flex', flexDirection: 'column', minHeight: 0 }}>
          {!authenticated ? (
            <div
              style={{
                flex: 1,
                padding: '1.5rem',
                display: 'flex',
                flexDirection: 'column',
                alignItems: 'center',
                justifyContent: 'center',
                textAlign: 'center',
                gap: '0.55rem',
              }}
            >
              <div style={{ fontSize: '0.9rem', fontWeight: 700 }}>Sign in to chat</div>
              <div style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)' }}>
                Message friends directly from any page.
              </div>
              <Link href="/login" onClick={() => setOpen(false)} className="poko-btn poko-btn-blue" style={{ height: 34, marginTop: 4 }}>
                Sign In
              </Link>
            </div>
          ) : composeOpen ? (
            <form
              onSubmit={(e) => {
                e.preventDefault();
                const target = newRecipient.trim();
                if (target.length >= 2) {
                  setNewRecipient('');
                  openConversation(target);
                }
              }}
              style={{
                flex: 1,
                padding: '0.9rem',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.75rem',
              }}
            >
              <label style={{ fontSize: '0.78rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>
                Start a conversation
              </label>
              <input
                type="text"
                required
                minLength={2}
                maxLength={32}
                value={newRecipient}
                onChange={(e) => setNewRecipient(e.target.value)}
                placeholder="Enter username"
                aria-label="Recipient username"
                className="poko-input"
                style={{ height: 36, fontSize: '0.82rem' }}
              />
              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.45rem', marginTop: 'auto' }}>
                <button
                  type="button"
                  onClick={() => setComposeOpen(false)}
                  className="poko-btn poko-btn-ghost"
                  style={{ height: 32, fontSize: '0.8rem' }}
                >
                  Cancel
                </button>
                <button
                  type="submit"
                  disabled={newRecipient.trim().length < 2}
                  className="poko-btn poko-btn-blue"
                  style={{ height: 32, fontSize: '0.8rem' }}
                >
                  Chat
                </button>
              </div>
            </form>
          ) : activePeer ? (
            <>
              <div
                ref={scrollRef}
                style={{
                  flex: 1,
                  overflowY: 'auto',
                  padding: '0.85rem',
                  display: 'flex',
                  flexDirection: 'column',
                  gap: '0.5rem',
                }}
              >
                {activeThread.length === 0 ? (
                  <div style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', textAlign: 'center', marginTop: '2.5rem' }}>
                    No messages with {activePeer} yet.
                  </div>
                ) : (
                  activeThread.map((m) => {
                    const mine = Boolean(me && m.from.toLowerCase() === me.toLowerCase());
                    return (
                      <div
                        key={m.id}
                        style={{
                          alignSelf: mine ? 'flex-end' : 'flex-start',
                          maxWidth: '82%',
                          display: 'flex',
                          flexDirection: 'column',
                          alignItems: mine ? 'flex-end' : 'flex-start',
                          gap: 2,
                        }}
                      >
                        <div
                          style={{
                            padding: '0.5rem 0.75rem',
                            borderRadius: 12,
                            background: mine ? 'var(--poko-blue)' : 'var(--poko-surface-elevated)',
                            color: mine ? '#fff' : 'var(--poko-text)',
                            fontSize: '0.82rem',
                            lineHeight: 1.38,
                            wordBreak: 'break-word',
                          }}
                        >
                          {m.body}
                        </div>
                        <span style={{ fontSize: '0.66rem', color: 'var(--poko-text-dim)', padding: '0 4px' }}>
                          {formatShortDate(m.at)}
                        </span>
                      </div>
                    );
                  })
                )}
              </div>

              {sendError && (
                <div style={{ padding: '0 0.75rem 0.3rem', fontSize: '0.72rem', color: 'var(--poko-danger)' }}>
                  {sendError}
                </div>
              )}

              <form
                onSubmit={handleSend}
                style={{
                  padding: '0.65rem',
                  borderTop: '1px solid var(--poko-border-muted)',
                  display: 'flex',
                  gap: '0.45rem',
                }}
              >
                <input
                  type="text"
                  value={draft}
                  onChange={(e) => setDraft(e.target.value)}
                  maxLength={400}
                  placeholder={`Message ${activePeer}...`}
                  aria-label="Message"
                  className="poko-input"
                  style={{ flex: 1, height: 34, fontSize: '0.82rem' }}
                />
                <button
                  type="submit"
                  disabled={sending || !draft.trim()}
                  className="poko-btn poko-btn-blue"
                  style={{ height: 34, padding: '0 0.75rem', fontSize: '0.8rem' }}
                >
                  Send
                </button>
              </form>
            </>
          ) : (
            <>
              <div style={{ padding: '0.65rem', borderBottom: '1px solid var(--poko-border-muted)' }}>
                <div style={{ position: 'relative' }}>
                  <svg
                    width={14}
                    height={14}
                    viewBox="0 0 24 24"
                    fill="none"
                    stroke="currentColor"
                    strokeWidth={2}
                    strokeLinecap="round"
                    strokeLinejoin="round"
                    aria-hidden="true"
                    style={{ position: 'absolute', left: 10, top: '50%', transform: 'translateY(-50%)', opacity: 0.55 }}
                  >
                    <circle cx="11" cy="11" r="7" />
                    <path d="m20 20-3.5-3.5" />
                  </svg>
                  <input
                    type="search"
                    value={search}
                    onChange={(e) => setSearch(e.target.value)}
                    placeholder="Search for friends"
                    aria-label="Search for friends"
                    className="poko-input"
                    style={{ width: '100%', height: 34, paddingLeft: 32, fontSize: '0.8rem' }}
                  />
                </div>
              </div>

              <div style={{ flex: 1, overflowY: 'auto', padding: '0.4rem' }}>
                {visiblePeers.length === 0 ? (
                  <div
                    style={{
                      padding: '2.5rem 1rem',
                      textAlign: 'center',
                      fontSize: '0.8rem',
                      color: 'var(--poko-text-muted)',
                      display: 'flex',
                      flexDirection: 'column',
                      alignItems: 'center',
                      gap: '0.5rem',
                    }}
                  >
                    <span>No conversations yet.</span>
                    <Link href="/social" onClick={() => setOpen(false)} style={{ color: 'var(--poko-text)', fontWeight: 600 }}>
                      Add friends
                    </Link>
                  </div>
                ) : (
                  visiblePeers.map(({ name, last, unread, status, avatarColors }) => (
                    <button
                      key={name}
                      type="button"
                      onClick={() => openConversation(name)}
                      style={{
                        width: '100%',
                        padding: '0.55rem 0.65rem',
                        borderRadius: 10,
                        border: 0,
                        background: 'transparent',
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.65rem',
                        textAlign: 'left',
                        cursor: 'pointer',
                        color: 'var(--poko-text)',
                      }}
                    >
                      <span
                        aria-hidden="true"
                        style={{
                          position: 'relative',
                          display: 'inline-flex',
                          flexShrink: 0,
                        }}
                      >
                        <PokoHeadshot
                          size={36}
                          headColor={avatarColors?.head}
                          torsoColor={avatarColors?.torso}
                          armsColor={avatarColors?.arms}
                          legsColor={avatarColors?.legs}
                          armLColor={avatarColors?.armL}
                          armRColor={avatarColors?.armR}
                          legLColor={avatarColors?.legL}
                          legRColor={avatarColors?.legR}
                          border="1px solid var(--poko-border-muted)"
                        />
                        {status && status !== 'offline' && (
                          <span
                            style={{
                              position: 'absolute',
                              right: 0,
                              bottom: 0,
                              width: 10,
                              height: 10,
                              borderRadius: '50%',
                              background: status === 'playing' ? 'var(--poko-green)' : 'var(--poko-blue)',
                              border: '2px solid var(--poko-surface)',
                            }}
                          />
                        )}
                      </span>
                      <div style={{ minWidth: 0, flex: 1 }}>
                        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6 }}>
                          <span style={{ fontSize: '0.84rem', fontWeight: 650, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                            {name}
                          </span>
                          {last && (
                            <span style={{ fontSize: '0.68rem', color: 'var(--poko-text-dim)', flexShrink: 0 }}>
                              {formatShortDate(last.at)}
                            </span>
                          )}
                        </div>
                        {last && (
                          <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6, marginTop: 1 }}>
                            <span style={{ fontSize: '0.74rem', color: unread > 0 ? 'var(--poko-text)' : 'var(--poko-text-muted)', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                              {last.body}
                            </span>
                            {unread > 0 && (
                              <span
                                style={{
                                  minWidth: 16,
                                  height: 16,
                                  padding: '0 4px',
                                  borderRadius: 999,
                                  background: 'var(--poko-blue)',
                                  color: '#fff',
                                  fontSize: '0.65rem',
                                  fontWeight: 700,
                                  display: 'inline-flex',
                                  alignItems: 'center',
                                  justifyContent: 'center',
                                }}
                              >
                                {unread}
                              </span>
                            )}
                          </div>
                        )}
                      </div>
                    </button>
                  ))
                )}
              </div>
            </>
          )}
        </div>
      </div>
    </div>
  );
}
