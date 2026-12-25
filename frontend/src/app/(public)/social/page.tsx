'use client';

import Link from 'next/link';
import { useCallback, useEffect, useState } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { UserBadgeIcon, type UserBadge } from '@/components/ui/BadgeIcon';
import { SkeletonRows } from '@/components/ui/Skeleton';
import { EmptyState } from '@/components/ui/EmptyState';
import { friendsFilterEmptyState } from '@/lib/ui/empty-states';
import type {
  FriendEntry,
  FriendRequestEntry,
  PlayerSearchResult,
} from '@/lib/social/friend-entry';

const TABS = ['Friends', 'Following', 'Followers', 'Requests'] as const;
type SocialTab = (typeof TABS)[number];

interface SocialResponse {
  authenticated?: boolean;
  friends?: FriendEntry[];
  incomingRequests?: FriendRequestEntry[];
  outgoingRequests?: FriendRequestEntry[];
  results?: PlayerSearchResult[];
  status?: string;
  error?: string;
}

function BadgeRow({ badges }: { badges?: UserBadge[] }) {
  if (!badges || badges.length === 0) return null;
  return (
    <span style={{ display: 'inline-flex', alignItems: 'center', gap: 3, flexShrink: 0 }}>
      {badges.map((b) => (
        <UserBadgeIcon key={b} badge={b} size={14} />
      ))}
    </span>
  );
}

function AvatarWithStatus({
  colors,
  size = 64,
  status,
}: {
  colors?: FriendEntry['avatarColors'];
  size?: number;
  status?: FriendEntry['status'];
}) {
  return (
    <span style={{ position: 'relative', display: 'inline-flex', flexShrink: 0 }}>
      <PokoHeadshot
        size={size}
        headColor={colors?.head}
        torsoColor={colors?.torso}
        armsColor={colors?.arms}
        legsColor={colors?.legs}
        armLColor={colors?.armL}
        armRColor={colors?.armR}
        legLColor={colors?.legL}
        legRColor={colors?.legR}
        border="1px solid var(--poko-border-muted)"
      />
      {status && status !== 'offline' && (
        <span
          aria-label={status}
          style={{
            position: 'absolute',
            right: 1,
            bottom: 1,
            width: Math.max(12, Math.round(size * 0.22)),
            height: Math.max(12, Math.round(size * 0.22)),
            borderRadius: '50%',
            background: status === 'playing' ? 'var(--poko-green)' : 'var(--poko-blue)',
            border: '2px solid var(--poko-surface)',
          }}
        />
      )}
    </span>
  );
}

export default function SocialPage() {
  const [tab, setTab] = useState<SocialTab>('Friends');
  const [authenticated, setAuthenticated] = useState(false);
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [following, setFollowing] = useState<Array<{ username: string; avatarColors?: FriendEntry['avatarColors']; badges?: UserBadge[] }>>([]);
  const [followers, setFollowers] = useState<Array<{ username: string; avatarColors?: FriendEntry['avatarColors']; badges?: UserBadge[] }>>([]);
  const [incoming, setIncoming] = useState<FriendRequestEntry[]>([]);
  const [outgoing, setOutgoing] = useState<FriendRequestEntry[]>([]);
  const [search, setSearch] = useState('');
  const [adding, setAdding] = useState(false);
  const [peopleQuery, setPeopleQuery] = useState('');
  const [peopleResults, setPeopleResults] = useState<PlayerSearchResult[]>([]);
  const [peopleLoading, setPeopleLoading] = useState(false);
  const [busyUser, setBusyUser] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);

  const applyPayload = useCallback((data: SocialResponse) => {
    if (typeof data.authenticated === 'boolean') setAuthenticated(data.authenticated);
    if (Array.isArray(data.friends)) setFriends(data.friends);
    if (Array.isArray(data.incomingRequests)) setIncoming(data.incomingRequests);
    if (Array.isArray(data.outgoingRequests)) setOutgoing(data.outgoingRequests);
  }, []);

  const loadSocial = useCallback(() => {
    return Promise.all([
      fetch('/api/player/social', { cache: 'no-store' })
        .then((r) => r.json() as Promise<SocialResponse>)
        .catch(() => ({ authenticated: false })),
      fetch('/api/player/follow', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ following?: typeof following; followers?: typeof followers }>)
        .catch(() => ({ following: [], followers: [] })),
    ])
      .then(([data, followData]) => {
        applyPayload(data);
        if (Array.isArray(followData.following)) setFollowing(followData.following);
        if (Array.isArray(followData.followers)) setFollowers(followData.followers);
      })
      .finally(() => setLoading(false));
  }, [applyPayload]);

  useEffect(() => {
    const paramTab = new URLSearchParams(window.location.search).get('tab')?.toLowerCase();
    if (paramTab === 'following') setTab('Following');
    else if (paramTab === 'followers') setTab('Followers');
    else if (paramTab === 'requests') setTab('Requests');
    loadSocial();
    const onChange = () => loadSocial();
    window.addEventListener('pokox-state-changed', onChange);
    return () => window.removeEventListener('pokox-state-changed', onChange);
  }, [loadSocial]);

  async function handleFollowAction(action: 'follow' | 'unfollow', username: string) {
    if (busyUser) return;
    setBusyUser(username);
    setError(null);
    try {
      const res = await fetch('/api/player/follow', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action, username }),
      });
      const data = (await res.json()) as {
        following?: typeof following;
        followers?: typeof followers;
        error?: string;
      };
      if (!res.ok) {
        setError(data.error ?? 'Could not update follow status.');
        return;
      }
      if (Array.isArray(data.following)) setFollowing(data.following);
      if (Array.isArray(data.followers)) setFollowers(data.followers);
    } finally {
      setBusyUser(null);
    }
  }

  const loadPeople = useCallback((q: string) => {
    setPeopleLoading(true);
    fetch(`/api/player/social?q=${encodeURIComponent(q.trim())}`, { cache: 'no-store' })
      .then((r) => r.json() as Promise<SocialResponse>)
      .then((data) => {
        applyPayload(data);
        setPeopleResults(Array.isArray(data.results) ? data.results : []);
      })
      .catch(() => setPeopleResults([]))
      .finally(() => setPeopleLoading(false));
  }, [applyPayload]);

  useEffect(() => {
    if (!adding || !authenticated) return;
    const timer = window.setTimeout(() => loadPeople(peopleQuery), 160);
    return () => window.clearTimeout(timer);
  }, [adding, authenticated, peopleQuery, loadPeople]);

  useEffect(() => {
    if (!adding) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setAdding(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [adding]);

  async function postAction(
    action: 'request' | 'accept' | 'decline' | 'cancel' | 'remove',
    username: string,
    successMessage?: string,
  ) {
    if (busyUser) return;
    setError(null);
    setNotice(null);
    setBusyUser(username);
    try {
      const res = await fetch('/api/player/social', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action, username }),
      });
      const data = (await res.json()) as SocialResponse;
      if (!res.ok) {
        setError(data.error ?? 'Action failed. Try again.');
        return;
      }
      applyPayload(data);
      if (data.status === 'accepted' && action === 'request') {
        setNotice(`You and @${username} are now friends.`);
      } else if (data.status === 'exists' && action === 'request') {
        setNotice(`A request or friendship with @${username} already exists.`);
      } else if (successMessage) {
        setNotice(successMessage);
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      if (adding) loadPeople(peopleQuery);
    } catch {
      setError('Network error. Try again.');
    } finally {
      setBusyUser(null);
    }
  }

  const visibleFriends = friends.filter((f) =>
    f.username.toLowerCase().includes(search.trim().toLowerCase()),
  );

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.15rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">My Friends</h1>
        {authenticated && (
          <button
            type="button"
            onClick={() => {
              setAdding((v) => !v);
              setError(null);
              setPeopleQuery('');
            }}
            className={adding ? 'poko-btn poko-btn-ghost' : 'poko-btn poko-btn-blue'}
            style={{ height: 34 }}
          >
            {adding ? 'Close' : 'Add Friend'}
          </button>
        )}
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Friends sections" style={{ marginBottom: 0 }}>
        {TABS.map((t) => {
          const active = tab === t;
          const badgeCount = t === 'Requests' ? incoming.length : 0;
          return (
            <button
              key={t}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setTab(t)}
              className={active ? 'poko-tab active' : 'poko-tab'}
              style={{ display: 'inline-flex', alignItems: 'center', gap: '0.4rem' }}
            >
              <span>{t}</span>
              {badgeCount > 0 && (
                <span
                  style={{
                    minWidth: 18,
                    height: 18,
                    padding: '0 5px',
                    borderRadius: 999,
                    background: 'var(--poko-blue)',
                    color: '#fff',
                    fontSize: '0.7rem',
                    fontWeight: 700,
                    display: 'inline-flex',
                    alignItems: 'center',
                    justifyContent: 'center',
                  }}
                >
                  {badgeCount}
                </span>
              )}
            </button>
          );
        })}
      </div>

      {adding && authenticated && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Find and add friends"
          onClick={() => setAdding(false)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1200,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
            background: 'rgba(0, 0, 0, 0.55)',
            backdropFilter: 'blur(4px)',
          }}
        >
          <div
            className="poko-animate-in"
            onClick={(e) => e.stopPropagation()}
            style={{
              width: '100%',
              maxWidth: 520,
              maxHeight: '80vh',
              borderRadius: 12,
              background: 'var(--poko-surface-hover)',
              border: '1px solid var(--poko-border)',
              boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
              padding: '1.25rem',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.9rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>Add Friend</h2>
              <button
                type="button"
                aria-label="Close"
                onClick={() => setAdding(false)}
                className="poko-icon-btn"
              >
                ×
              </button>
            </div>

            <div style={{ position: 'relative' }}>
              <svg
                width={15}
                height={15}
                viewBox="0 0 24 24"
                fill="none"
                stroke="currentColor"
                strokeWidth={2}
                strokeLinecap="round"
                strokeLinejoin="round"
                aria-hidden="true"
                style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.55 }}
              >
                <circle cx="11" cy="11" r="7" />
                <path d="m20 20-3.5-3.5" />
              </svg>
              <input
                id="search-people-input"
                type="search"
                autoFocus
                aria-label="Search players by username"
                className="poko-input"
                value={peopleQuery}
                onChange={(e) => setPeopleQuery(e.target.value)}
                placeholder="Search players by username..."
                style={{ width: '100%', height: 38, paddingLeft: 36 }}
              />
            </div>

            {error && (
              <div role="alert" style={{ fontSize: '0.8rem', color: 'var(--poko-danger)' }}>
                {error}
              </div>
            )}

            <div style={{ overflowY: 'auto', display: 'flex', flexDirection: 'column', gap: '0.5rem', minHeight: 120 }}>
              {peopleLoading ? (
                <SkeletonRows rows={3} withAvatar label="Searching players" />
              ) : peopleResults.length === 0 ? (
                <div style={{ padding: '2rem 1rem', textAlign: 'center', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                  No players found{peopleQuery.trim() ? ` matching "${peopleQuery.trim()}"` : ''}.
                </div>
              ) : (
                peopleResults.map((player) => {
                  const busy = busyUser === player.username;
                  return (
                    <div
                      key={player.username}
                      style={{
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.75rem',
                        padding: '0.65rem 0.75rem',
                        borderRadius: 8,
                        background: 'var(--poko-surface)',
                      }}
                    >
                      <AvatarWithStatus colors={player.avatarColors} size={48} />
                      <div style={{ flex: 1, minWidth: 0 }}>
                        <div style={{ display: 'flex', alignItems: 'center', gap: 5, fontWeight: 700, fontSize: '0.9rem' }}>
                          <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                            {player.username}
                          </span>
                          <BadgeRow badges={player.badges} />
                        </div>
                        <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                          @{player.username}
                        </div>
                      </div>
                      <div style={{ flexShrink: 0, display: 'flex', gap: '0.35rem' }}>
                        {player.relationship === 'self' ? (
                          <span style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)', padding: '0 0.5rem' }}>
                            You
                          </span>
                        ) : player.relationship === 'friends' ? (
                          <span className="poko-btn poko-btn-ghost" style={{ height: 30, fontSize: '0.76rem', pointerEvents: 'none' }}>
                            Friends
                          </span>
                        ) : player.relationship === 'outgoing' ? (
                          <button
                            type="button"
                            disabled={busy}
                            onClick={() => postAction('cancel', player.username, `Cancelled request to @${player.username}.`)}
                            className="poko-btn poko-btn-ghost"
                            style={{ height: 30, fontSize: '0.76rem' }}
                          >
                            {busy ? '...' : 'Pending'}
                          </button>
                        ) : player.relationship === 'incoming' ? (
                          <button
                            type="button"
                            disabled={busy}
                            onClick={() => postAction('accept', player.username, `You and @${player.username} are now friends.`)}
                            className="poko-btn poko-btn-blue"
                            style={{ height: 30, fontSize: '0.76rem' }}
                          >
                            {busy ? '...' : 'Accept'}
                          </button>
                        ) : (
                          <button
                            type="button"
                            disabled={busy}
                            onClick={() => postAction('request', player.username, `Friend request sent to @${player.username}.`)}
                            className="poko-btn poko-btn-blue"
                            style={{ height: 30, fontSize: '0.76rem' }}
                          >
                            {busy ? 'Sending...' : 'Add Friend'}
                          </button>
                        )}
                      </div>
                    </div>
                  );
                })
              )}
            </div>
          </div>
        </div>
      )}

      {notice && (
        <div
          role="status"
          style={{
            borderRadius: 8,
            background: 'var(--poko-surface)',
            padding: '0.7rem 1rem',
            fontSize: '0.84rem',
            color: 'var(--poko-green)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
          }}
        >
          <span>{notice}</span>
          <button type="button" onClick={() => setNotice(null)} className="poko-icon-btn" aria-label="Dismiss">×</button>
        </div>
      )}

      {error && !adding && (
        <div
          role="alert"
          style={{
            borderRadius: 8,
            background: 'var(--poko-surface)',
            padding: '0.7rem 1rem',
            fontSize: '0.84rem',
            color: 'var(--poko-danger)',
          }}
        >
          {error}
        </div>
      )}

      {loading ? (
        <SkeletonRows rows={4} withAvatar label="Loading friends" />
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
            <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Sign in to view your friends</div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
              Send friend requests and see when players are online.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : tab === 'Requests' ? (
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
          <section style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
            <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
              Incoming Requests ({incoming.length})
            </h2>
            {incoming.length === 0 ? (
              <div
                style={{
                  borderRadius: 8,
                  background: 'var(--poko-surface)',
                  padding: '2rem 1.5rem',
                  textAlign: 'center',
                  color: 'var(--poko-text-muted)',
                  fontSize: '0.84rem',
                }}
              >
                No pending friend requests.
              </div>
            ) : (
              <div
                style={{
                  display: 'grid',
                  gridTemplateColumns: 'repeat(auto-fill, minmax(280px, 1fr))',
                  gap: '0.75rem',
                }}
              >
                {incoming.map((reqItem) => {
                  const busy = busyUser === reqItem.username;
                  return (
                    <div
                      key={reqItem.username}
                      style={{
                        padding: '0.9rem 1rem',
                        borderRadius: 8,
                        background: 'var(--poko-surface)',
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.85rem',
                      }}
                    >
                      <AvatarWithStatus colors={reqItem.avatarColors} size={64} />
                      <div style={{ flex: 1, minWidth: 0 }}>
                        <div style={{ display: 'flex', alignItems: 'center', gap: 5, fontWeight: 700, fontSize: '0.92rem' }}>
                          <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                            {reqItem.username}
                          </span>
                          <BadgeRow badges={reqItem.badges} />
                        </div>
                        <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)', marginBottom: '0.5rem' }}>
                          @{reqItem.username}
                        </div>
                        <div style={{ display: 'flex', gap: '0.45rem' }}>
                          <button
                            type="button"
                            disabled={busy}
                            onClick={() => postAction('accept', reqItem.username, `You and @${reqItem.username} are now friends.`)}
                            className="poko-btn poko-btn-blue"
                            style={{ height: 30, fontSize: '0.76rem', flex: 1 }}
                          >
                            Accept
                          </button>
                          <button
                            type="button"
                            disabled={busy}
                            onClick={() => postAction('decline', reqItem.username, `Declined friend request from @${reqItem.username}.`)}
                            className="poko-btn poko-btn-ghost"
                            style={{ height: 30, fontSize: '0.76rem', flex: 1 }}
                          >
                            Decline
                          </button>
                        </div>
                      </div>
                    </div>
                  );
                })}
              </div>
            )}
          </section>

          {outgoing.length > 0 && (
            <section style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
              <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
                Sent Requests ({outgoing.length})
              </h2>
              <div
                style={{
                  display: 'grid',
                  gridTemplateColumns: 'repeat(auto-fill, minmax(280px, 1fr))',
                  gap: '0.75rem',
                }}
              >
                {outgoing.map((reqItem) => {
                  const busy = busyUser === reqItem.username;
                  return (
                    <div
                      key={reqItem.username}
                      style={{
                        padding: '0.9rem 1rem',
                        borderRadius: 8,
                        background: 'var(--poko-surface)',
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.85rem',
                      }}
                    >
                      <AvatarWithStatus colors={reqItem.avatarColors} size={56} />
                      <div style={{ flex: 1, minWidth: 0 }}>
                        <div style={{ display: 'flex', alignItems: 'center', gap: 5, fontWeight: 700, fontSize: '0.9rem' }}>
                          <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                            {reqItem.username}
                          </span>
                          <BadgeRow badges={reqItem.badges} />
                        </div>
                        <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                          @{reqItem.username} · Pending
                        </div>
                      </div>
                      <button
                        type="button"
                        disabled={busy}
                        onClick={() => postAction('cancel', reqItem.username, `Cancelled request to @${reqItem.username}.`)}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 30, fontSize: '0.76rem' }}
                      >
                        Cancel
                      </button>
                    </div>
                  );
                })}
              </div>
            </section>
          )}
        </div>
      ) : tab === 'Following' || tab === 'Followers' ? (
        (() => {
          const list = tab === 'Following' ? following : followers;
          const followingSet = new Set(following.map((f) => f.username.toLowerCase()));
          return (
            <section style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
              <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
                {tab} ({list.length})
              </h2>
              {list.length === 0 ? (
                <div
                  style={{
                    borderRadius: 8,
                    background: 'var(--poko-surface)',
                    padding: '2.5rem 1.5rem',
                    textAlign: 'center',
                    color: 'var(--poko-text-muted)',
                    fontSize: '0.84rem',
                  }}
                >
                  {tab === 'Following' ? 'Not following anyone yet.' : 'No followers yet.'}
                </div>
              ) : (
                <div
                  style={{
                    display: 'grid',
                    gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))',
                    gap: '0.75rem',
                  }}
                >
                  {list.map((u) => {
                    const isFollowingThis = followingSet.has(u.username.toLowerCase());
                    return (
                      <div
                        key={u.username}
                        style={{
                          padding: '0.9rem 1rem',
                          borderRadius: 8,
                          background: 'var(--poko-surface)',
                          display: 'flex',
                          alignItems: 'center',
                          gap: '0.85rem',
                        }}
                      >
                        <Link
                          href={`/users/${encodeURIComponent(u.username)}`}
                          style={{ display: 'flex', alignItems: 'center', gap: '0.85rem', flex: 1, minWidth: 0, textDecoration: 'none', color: 'inherit' }}
                        >
                          <AvatarWithStatus colors={u.avatarColors} size={56} />
                          <div style={{ flex: 1, minWidth: 0 }}>
                            <div style={{ display: 'flex', alignItems: 'center', gap: 5, fontWeight: 700, fontSize: '0.92rem' }}>
                              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                                {u.username}
                              </span>
                              <BadgeRow badges={u.badges} />
                            </div>
                            <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                              @{u.username}
                            </div>
                          </div>
                        </Link>
                        <button
                          type="button"
                          disabled={busyUser === u.username}
                          onClick={() => handleFollowAction(isFollowingThis ? 'unfollow' : 'follow', u.username)}
                          className={isFollowingThis ? 'poko-btn poko-btn-ghost' : 'poko-btn poko-btn-blue'}
                          style={{ height: 30, fontSize: '0.76rem', flexShrink: 0 }}
                        >
                          {isFollowingThis ? 'Unfollow' : 'Follow'}
                        </button>
                      </div>
                    );
                  })}
                </div>
              )}
            </section>
          );
        })()
      ) : (
        <>
          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'space-between',
              flexWrap: 'wrap',
              gap: '0.75rem',
            }}
          >
            <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
              Friends ({friends.length})
            </h2>
            <div style={{ position: 'relative', width: '100%', maxWidth: 260 }}>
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
                style={{ position: 'absolute', left: 11, top: '50%', transform: 'translateY(-50%)', opacity: 0.55 }}
              >
                <circle cx="11" cy="11" r="7" />
                <path d="m20 20-3.5-3.5" />
              </svg>
              <input
                id="search-friends-input"
                name="searchFriends"
                type="search"
                className="poko-input"
                value={search}
                onChange={(e) => setSearch(e.target.value)}
                placeholder="Search Friends"
                aria-label="Search Friends"
                style={{ width: '100%', height: 36, paddingLeft: 34, fontSize: '0.82rem' }}
              />
            </div>
          </div>

          {visibleFriends.length === 0 ? (
            <EmptyState
              {...friendsFilterEmptyState(friends.length, search.trim())}
              onCtaClick={
                friends.length > 0 && search.trim()
                  ? () => setSearch('')
                  : undefined
              }
            />
          ) : (
            <div
              style={{
                display: 'grid',
                gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))',
                gap: '0.75rem',
              }}
            >
              {visibleFriends.map((friend) => (
                <div
                  key={friend.username}
                  style={{
                    padding: '0.9rem 1rem',
                    borderRadius: 8,
                    background: 'var(--poko-surface)',
                    display: 'flex',
                    alignItems: 'center',
                    gap: '0.85rem',
                  }}
                >
                  <Link
                    href={`/users/${encodeURIComponent(friend.username)}`}
                    style={{ display: 'flex', alignItems: 'center', gap: '0.85rem', flex: 1, minWidth: 0, textDecoration: 'none', color: 'inherit' }}
                  >
                    <AvatarWithStatus colors={friend.avatarColors} size={68} status={friend.status} />

                    <div style={{ flex: 1, minWidth: 0 }}>
                      <div style={{ display: 'flex', alignItems: 'center', gap: 5, fontWeight: 700, fontSize: '0.92rem' }}>
                        <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                          {friend.username}
                        </span>
                        <BadgeRow badges={friend.badges} />
                      </div>
                      <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                        @{friend.username}
                      </div>
                      <div
                        style={{
                          fontSize: '0.74rem',
                          marginTop: 2,
                          color: friend.status === 'playing' ? 'var(--poko-green)' : 'var(--poko-text-muted)',
                        }}
                      >
                        {friend.status === 'playing'
                          ? `Playing ${friend.gameTitle ?? friend.gameWord ?? ''}`
                          : friend.status === 'online'
                            ? 'Online'
                            : 'Offline'}
                      </div>
                    </div>
                  </Link>

                  <div style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem', flexShrink: 0 }}>
                    {friend.status === 'playing' && friend.gameWord && (
                      <Link href={`/games/${friend.gameWord}`} className="poko-btn poko-btn-blue" style={{ height: 26, fontSize: '0.72rem', padding: '0 0.65rem' }}>
                        Join
                      </Link>
                    )}
                    <button
                      type="button"
                      onClick={() => postAction('remove', friend.username, `Removed @${friend.username} from friends.`)}
                      className="poko-btn poko-btn-ghost"
                      style={{ height: 26, fontSize: '0.72rem', padding: '0 0.65rem' }}
                    >
                      Remove
                    </button>
                  </div>
                </div>
              ))}
            </div>
          )}
        </>
      )}
    </main>
  );
}
