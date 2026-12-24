'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { SkeletonRows } from '@/components/ui/Skeleton';
import type { FriendEntry } from '@/app/api/player/social/route';

const TABS = ['Friends', 'Following', 'Followers', 'Requests'] as const;
type SocialTab = (typeof TABS)[number];

export default function SocialPage() {
  const [tab, setTab] = useState<SocialTab>('Friends');
  const [authenticated, setAuthenticated] = useState(false);
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [search, setSearch] = useState('');
  const [adding, setAdding] = useState(false);
  const [newFriend, setNewFriend] = useState('');
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    fetch('/api/player/social', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; friends: FriendEntry[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setFriends(Array.isArray(data.friends) ? data.friends : []);
      })
      .finally(() => setLoading(false));
  }, []);

  async function handleAdd(e: React.FormEvent) {
    e.preventDefault();
    setError(null);
    const res = await fetch('/api/player/social', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'add', username: newFriend }),
    });
    const data = (await res.json()) as { error?: string; friends?: FriendEntry[] };
    if (!res.ok) {
      setError(data.error ?? 'Could not add friend.');
      return;
    }
    setNewFriend('');
    setAdding(false);
    if (Array.isArray(data.friends)) setFriends(data.friends);
  }

  async function handleRemove(username: string) {
    const res = await fetch('/api/player/social', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'remove', username }),
    });
    const data = (await res.json()) as { friends?: FriendEntry[] };
    if (res.ok && Array.isArray(data.friends)) setFriends(data.friends);
  }

  const visibleFriends = friends.filter((f) =>
    f.username.toLowerCase().includes(search.trim().toLowerCase()),
  );

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.15rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">My Friends</h1>
        {authenticated && (
          <button
            type="button"
            onClick={() => {
              setAdding((v) => !v);
              setError(null);
            }}
            className={adding ? 'poko-btn poko-btn-ghost' : 'poko-btn poko-btn-blue'}
            style={{ height: 34 }}
          >
            {adding ? 'Cancel' : 'Add Friend'}
          </button>
        )}
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Friends sections" style={{ marginBottom: 0 }}>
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

      {adding && authenticated && (
        <section className="poko-card" style={{ padding: '0.9rem 1.1rem', borderRadius: 12 }}>
          <form onSubmit={handleAdd} style={{ display: 'flex', gap: '0.6rem', flexWrap: 'wrap' }}>
            <input
              id="add-friend-username"
              name="friendUsername"
              type="text"
              required
              minLength={3}
              maxLength={32}
              aria-label="Friend username"
              className="poko-input"
              value={newFriend}
              onChange={(e) => setNewFriend(e.target.value)}
              placeholder="Enter username"
              style={{ flex: '1 1 220px', maxWidth: 320, height: 34, fontSize: '0.82rem' }}
            />
            <button type="submit" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
              Add
            </button>
          </form>
          {error && <div style={{ marginTop: 8, fontSize: '0.76rem', color: '#fca5a5' }}>{error}</div>}
        </section>
      )}

      {loading ? (
        <SkeletonRows rows={4} withAvatar label="Loading friends" />
      ) : !authenticated ? (
        <section
          className="poko-card"
          style={{
            borderRadius: 14,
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
              Add players by username and see when they are online.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : tab !== 'Friends' ? (
        <section
          className="poko-card"
          style={{
            borderRadius: 14,
            padding: '2.5rem 1.5rem',
            textAlign: 'center',
            color: 'var(--poko-text-muted)',
            fontSize: '0.84rem',
          }}
        >
          {tab === 'Requests'
            ? 'No pending friend requests.'
            : tab === 'Following'
              ? 'Not following anyone yet.'
              : 'No followers yet.'}
        </section>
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
                style={{ width: '100%', height: 34, paddingLeft: 34, borderRadius: 999, fontSize: '0.8rem' }}
              />
            </div>
          </div>

          {visibleFriends.length === 0 ? (
            <section
              className="poko-card"
              style={{
                borderRadius: 14,
                padding: '2.5rem 1.5rem',
                textAlign: 'center',
                color: 'var(--poko-text-muted)',
                fontSize: '0.84rem',
              }}
            >
              {friends.length === 0 ? 'You have not added any friends yet.' : 'No friends match your search.'}
            </section>
          ) : (
            <div
              style={{
                display: 'grid',
                gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))',
                gap: '0.8rem',
              }}
            >
              {visibleFriends.map((friend) => (
                <div
                  key={friend.username}
                  className="poko-card"
                  style={{
                    padding: '0.9rem 1rem',
                    borderRadius: 12,
                    display: 'flex',
                    alignItems: 'center',
                    gap: '0.8rem',
                  }}
                >
                  <div
                    aria-hidden="true"
                    style={{
                      position: 'relative',
                      width: 56,
                      height: 56,
                      borderRadius: '50%',
                      background: 'var(--poko-surface-elevated)',
                      border: '1px solid var(--poko-border-muted)',
                      display: 'inline-flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      fontWeight: 700,
                      fontSize: '0.95rem',
                      flexShrink: 0,
                    }}
                  >
                    {friend.username.slice(0, 2).toUpperCase()}
                    {friend.status !== 'offline' && (
                      <span
                        aria-label={friend.status}
                        style={{
                          position: 'absolute',
                          right: 1,
                          bottom: 1,
                          width: 13,
                          height: 13,
                          borderRadius: '50%',
                          background: friend.status === 'playing' ? '#10b981' : '#335fff',
                          border: '2px solid var(--poko-surface)',
                        }}
                      />
                    )}
                  </div>

                  <div style={{ flex: 1, minWidth: 0 }}>
                    <div style={{ fontWeight: 700, fontSize: '0.9rem', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {friend.username}
                    </div>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                      @{friend.username}
                    </div>
                    <div
                      style={{
                        fontSize: '0.74rem',
                        marginTop: 2,
                        color: friend.status === 'playing' ? '#34d399' : 'var(--poko-text-muted)',
                      }}
                    >
                      {friend.status === 'playing'
                        ? `Playing ${friend.gameTitle ?? friend.gameWord ?? ''}`
                        : friend.status === 'online'
                          ? 'Online'
                          : 'Offline'}
                    </div>
                  </div>

                  <div style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem', flexShrink: 0 }}>
                    {friend.status === 'playing' && friend.gameWord && (
                      <Link href={`/games/${friend.gameWord}`} className="poko-btn poko-btn-blue" style={{ height: 26, fontSize: '0.72rem', padding: '0 0.65rem' }}>
                        Join
                      </Link>
                    )}
                    <button
                      type="button"
                      onClick={() => handleRemove(friend.username)}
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
