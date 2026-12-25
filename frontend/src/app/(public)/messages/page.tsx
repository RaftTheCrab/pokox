'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { UserBadgeIcon, type UserBadge } from '@/components/ui/BadgeIcon';
import { SkeletonRows } from '@/components/ui/Skeleton';
import type { DirectMessage } from '@/app/api/player/messages/route';
import type { FriendEntry } from '@/lib/social/friend-entry';

const TABS = ['Inbox', 'Sent', 'Unread'] as const;
type MailTab = (typeof TABS)[number];

export default function MessagesPage() {
  const [tab, setTab] = useState<MailTab>('Inbox');
  const [authenticated, setAuthenticated] = useState(false);
  const [me, setMe] = useState<string | null>(null);
  const [messages, setMessages] = useState<DirectMessage[]>([]);
  const [peerMeta, setPeerMeta] = useState<Map<string, FriendEntry>>(new Map());
  const [composing, setComposing] = useState(false);
  const [to, setTo] = useState('');
  const [body, setBody] = useState('');
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const [sending, setSending] = useState(false);

  useEffect(() => {
    Promise.all([
      fetch('/api/player/messages', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ authenticated?: boolean; username?: string; messages?: DirectMessage[] }>)
        .catch(() => ({ authenticated: false, username: undefined, messages: [] })),
      fetch('/api/player/social', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ friends?: FriendEntry[] }>)
        .catch(() => ({ friends: [] })),
    ])
      .then(([data, social]) => {
        setAuthenticated(Boolean(data.authenticated));
        setMe(data.username ?? null);
        setMessages(Array.isArray(data.messages) ? data.messages : []);
        const map = new Map<string, FriendEntry>();
        for (const f of social.friends ?? []) {
          map.set(f.username.toLowerCase(), f);
        }
        setPeerMeta(map);
      })
      .finally(() => setLoading(false));
  }, []);

  async function handleSend(e: React.FormEvent) {
    e.preventDefault();
    setError(null);
    setSending(true);
    try {
      const res = await fetch('/api/player/messages', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ to, body }),
      });
      const data = (await res.json()) as { error?: string; messages?: DirectMessage[] };
      if (!res.ok) {
        setError(data.error ?? 'Could not send message.');
        return;
      }
      setBody('');
      setTo('');
      setComposing(false);
      if (Array.isArray(data.messages)) setMessages(data.messages);
    } finally {
      setSending(false);
    }
  }

  async function handleMarkRead(peer: string) {
    const res = await fetch('/api/player/messages', {
      method: 'PATCH',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ with: peer }),
    });
    if (res.ok) {
      setMessages((prev) =>
        prev.map((m) =>
          me && m.to.toLowerCase() === me.toLowerCase() && m.from.toLowerCase() === peer.toLowerCase()
            ? { ...m, read: true }
            : m,
        ),
      );
    }
  }

  const [activePeer, setActivePeer] = useState<string | null>(null);
  const [reply, setReply] = useState('');
  const [search, setSearch] = useState('');

  async function handleReply(e: React.FormEvent) {
    e.preventDefault();
    if (!activePeer || !reply.trim()) return;
    setError(null);
    setSending(true);
    try {
      const res = await fetch('/api/player/messages', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ to: activePeer, body: reply.trim() }),
      });
      const data = (await res.json()) as { error?: string; messages?: DirectMessage[] };
      if (!res.ok) {
        setError(data.error ?? 'Could not send message.');
        return;
      }
      setReply('');
      if (Array.isArray(data.messages)) setMessages(data.messages);
    } finally {
      setSending(false);
    }
  }

  // Group messages into unique peer conversations sorted by most recent
  const threadMap = new Map<string, { peer: string; messages: DirectMessage[]; last: DirectMessage; unread: number }>();
  for (const m of messages) {
    const isSent = Boolean(me && m.from.toLowerCase() === me.toLowerCase());
    const peerName = isSent ? m.to : m.from;
    const key = peerName.toLowerCase();
    const isUnread = !isSent && !m.read;
    const existing = threadMap.get(key);
    if (!existing) {
      threadMap.set(key, {
        peer: peerName,
        messages: [m],
        last: m,
        unread: isUnread ? 1 : 0,
      });
    } else {
      existing.messages.push(m);
      if (m.at >= existing.last.at) existing.last = m;
      if (isUnread) existing.unread += 1;
    }
  }

  const q = search.trim().toLowerCase();
  const threads = [...threadMap.values()]
    .filter((t) => {
      const matchesTab =
        tab === 'Unread'
          ? t.unread > 0
          : tab === 'Sent'
            ? t.messages.some((m) => me && m.from.toLowerCase() === me.toLowerCase())
            : true;
      const matchesQuery = !q || t.peer.toLowerCase().includes(q) || t.last.body.toLowerCase().includes(q);
      return matchesTab && matchesQuery;
    })
    .sort((a, b) => b.last.at.localeCompare(a.last.at));

  const selectedThread = activePeer ? threadMap.get(activePeer.toLowerCase()) ?? null : threads[0] ?? null;

  function selectThread(peer: string, unread: number) {
    setActivePeer(peer);
    setError(null);
    if (unread > 0) handleMarkRead(peer);
  }

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.15rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Messages</h1>
        {authenticated && (
          <button
            type="button"
            onClick={() => {
              setComposing((v) => !v);
              setError(null);
            }}
            className={composing ? 'poko-btn poko-btn-ghost' : 'poko-btn poko-btn-blue'}
          >
            {composing ? 'Cancel' : 'New Message'}
          </button>
        )}
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Message folders" style={{ marginBottom: 0 }}>
        {TABS.map((t) => {
          const active = tab === t;
          return (
            <button
              key={t}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setTab(t)}
              className={active ? 'poko-tab active' : 'poko-tab'}
            >
              {t}
            </button>
          );
        })}
      </div>

      {composing && authenticated && (
        <section className="poko-card poko-animate-in" style={{ borderRadius: 8, padding: '1rem 1.15rem' }}>
          <form onSubmit={handleSend} style={{ display: 'flex', flexDirection: 'column', gap: '0.65rem' }}>
            <input
              type="text"
              required
              minLength={2}
              maxLength={32}
              value={to}
              onChange={(e) => setTo(e.target.value)}
              placeholder="Recipient username"
              aria-label="Recipient username"
              className="poko-input"
              style={{ maxWidth: 260 }}
            />
            <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap' }}>
              <input
                type="text"
                required
                maxLength={400}
                value={body}
                onChange={(e) => setBody(e.target.value)}
                placeholder="Write a message"
                aria-label="Message"
                className="poko-input"
                style={{ flex: '1 1 240px' }}
              />
              <button type="submit" disabled={sending} className="poko-btn poko-btn-blue">
                {sending ? 'Sending...' : 'Send'}
              </button>
            </div>
            {error && <div style={{ fontSize: '0.8rem', color: 'var(--poko-danger)' }}>{error}</div>}
          </form>
        </section>
      )}

      {loading ? (
        <SkeletonRows rows={4} withAvatar label="Loading messages" />
      ) : !authenticated ? (
        <section
          className="poko-card"
          style={{
            borderRadius: 8,
            padding: '1.5rem',
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            flexWrap: 'wrap',
            gap: '1rem',
          }}
        >
          <div>
            <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Sign in to read messages</div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
              Chat directly with your friends on PokoX.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : (
        <section
          className="poko-card poko-messages-grid"
          style={{
            borderRadius: 8,
            border: '1px solid var(--poko-border-muted)',
            overflow: 'hidden',
            minHeight: 460,
          }}
        >
          {/* Left: Conversation list */}
          <div style={{ borderRight: '1px solid var(--poko-border-muted)', display: 'flex', flexDirection: 'column', minWidth: 0 }}>
            <div style={{ padding: '0.7rem', borderBottom: '1px solid var(--poko-border-muted)' }}>
              <input
                type="search"
                value={search}
                onChange={(e) => setSearch(e.target.value)}
                placeholder="Search conversations"
                aria-label="Search conversations"
                className="poko-input"
                style={{ width: '100%', height: 34, fontSize: '0.82rem' }}
              />
            </div>

            <div style={{ flex: 1, overflowY: 'auto' }}>
              {threads.length === 0 ? (
                <div style={{ padding: '2rem 1rem', textAlign: 'center', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                  {tab === 'Unread' ? 'No unread messages.' : 'No conversations yet.'}
                </div>
              ) : (
                threads.map((t) => {
                  const isActive = selectedThread?.peer.toLowerCase() === t.peer.toLowerCase();
                  return (
                    <button
                      key={t.peer}
                      type="button"
                      onClick={() => selectThread(t.peer, t.unread)}
                      style={{
                        width: '100%',
                        padding: '0.75rem 0.9rem',
                        border: 0,
                        borderBottom: '1px solid var(--poko-border-muted)',
                        background: isActive ? 'var(--poko-surface-elevated)' : 'transparent',
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.7rem',
                        textAlign: 'left',
                        cursor: 'pointer',
                        transition: 'background-color 100ms linear',
                      }}
                    >
                      <PokoHeadshot
                        size={38}
                        headColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.head}
                        torsoColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.torso}
                        armsColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.arms}
                        legsColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.legs}
                        armLColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.armL}
                        armRColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.armR}
                        legLColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.legL}
                        legRColor={peerMeta.get(t.peer.toLowerCase())?.avatarColors?.legR}
                        border="1px solid var(--poko-border-muted)"
                      />
                      <div style={{ minWidth: 0, flex: 1 }}>
                        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6 }}>
                          <span style={{ display: 'inline-flex', alignItems: 'center', gap: 4, minWidth: 0 }}>
                            <span style={{ fontWeight: t.unread > 0 ? 700 : 600, fontSize: '0.875rem', color: 'var(--poko-text)', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                              {t.peer}
                            </span>
                            {(peerMeta.get(t.peer.toLowerCase())?.badges ?? []).map((b: UserBadge) => (
                              <UserBadgeIcon key={b} badge={b} size={13} />
                            ))}
                          </span>
                          <span style={{ fontSize: '0.7rem', color: 'var(--poko-text-dim)', flexShrink: 0 }}>
                            {new Date(t.last.at).toLocaleDateString(undefined, { month: 'short', day: 'numeric' })}
                          </span>
                        </div>
                        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 6, marginTop: 2 }}>
                          <span style={{ fontSize: '0.78rem', color: t.unread > 0 ? 'var(--poko-text)' : 'var(--poko-text-muted)', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                            {t.last.body}
                          </span>
                          {t.unread > 0 && (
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
                                flexShrink: 0,
                              }}
                            >
                              {t.unread}
                            </span>
                          )}
                        </div>
                      </div>
                    </button>
                  );
                })
              )}
            </div>
          </div>

          {/* Right: Active thread bubbles + reply */}
          <div style={{ display: 'flex', flexDirection: 'column', minWidth: 0, background: 'var(--poko-bg)' }}>
            {selectedThread ? (
              <>
                <div style={{ padding: '0.75rem 1.1rem', borderBottom: '1px solid var(--poko-border-muted)', background: 'var(--poko-surface)', display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: '0.75rem' }}>
                  <Link
                    href={`/users/${encodeURIComponent(selectedThread.peer)}`}
                    style={{ display: 'inline-flex', alignItems: 'center', gap: '0.6rem', textDecoration: 'none', color: 'var(--poko-text)', fontWeight: 700, fontSize: '0.95rem', minWidth: 0 }}
                  >
                    <PokoHeadshot
                      size={30}
                      headColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.head}
                      torsoColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.torso}
                      armsColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.arms}
                      legsColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.legs}
                      armLColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.armL}
                      armRColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.armR}
                      legLColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.legL}
                      legRColor={peerMeta.get(selectedThread.peer.toLowerCase())?.avatarColors?.legR}
                      border="1px solid var(--poko-border-muted)"
                    />
                    <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>{selectedThread.peer}</span>
                    {peerMeta.get(selectedThread.peer.toLowerCase())?.badges?.map((b: UserBadge) => (
                      <UserBadgeIcon key={b} badge={b} size={14} />
                    ))}
                  </Link>
                  <Link href={`/users/${encodeURIComponent(selectedThread.peer)}`} className="poko-btn poko-btn-ghost" style={{ height: 28, fontSize: '0.74rem', padding: '0 0.6rem', flexShrink: 0 }}>
                    Profile
                  </Link>
                </div>

                <div style={{ flex: 1, overflowY: 'auto', padding: '1rem 1.1rem', display: 'flex', flexDirection: 'column', gap: '0.6rem' }}>
                  {selectedThread.messages.map((m) => {
                    const mine = Boolean(me && m.from.toLowerCase() === me.toLowerCase());
                    return (
                      <div
                        key={m.id}
                        style={{
                          alignSelf: mine ? 'flex-end' : 'flex-start',
                          maxWidth: '72%',
                          display: 'flex',
                          flexDirection: 'column',
                          alignItems: mine ? 'flex-end' : 'flex-start',
                          gap: 2,
                        }}
                      >
                        <div
                          style={{
                            padding: '0.55rem 0.85rem',
                            borderRadius: 12,
                            background: mine ? 'var(--poko-blue)' : 'var(--poko-surface-elevated)',
                            color: mine ? '#fff' : 'var(--poko-text)',
                            fontSize: '0.875rem',
                            lineHeight: 1.4,
                            wordBreak: 'break-word',
                          }}
                        >
                          {m.body}
                        </div>
                        <span style={{ fontSize: '0.68rem', color: 'var(--poko-text-dim)', padding: '0 4px' }}>
                          {new Date(m.at).toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' })}
                        </span>
                      </div>
                    );
                  })}
                </div>

                <form
                  onSubmit={handleReply}
                  style={{
                    padding: '0.75rem 1rem',
                    borderTop: '1px solid var(--poko-border-muted)',
                    background: 'var(--poko-surface)',
                    display: 'flex',
                    gap: '0.5rem',
                  }}
                >
                  <input
                    type="text"
                    value={reply}
                    onChange={(e) => setReply(e.target.value)}
                    maxLength={400}
                    placeholder={`Message ${selectedThread.peer}...`}
                    aria-label="Reply"
                    className="poko-input"
                    style={{ flex: 1 }}
                  />
                  <button type="submit" disabled={sending || !reply.trim()} className="poko-btn poko-btn-blue">
                    Send
                  </button>
                </form>
              </>
            ) : (
              <div style={{ flex: 1, display: 'flex', alignItems: 'center', justifyContent: 'center', color: 'var(--poko-text-muted)', fontSize: '0.875rem', padding: '2rem' }}>
                Select a conversation or start a new message.
              </div>
            )}
          </div>
        </section>
      )}
    </main>
  );
}
