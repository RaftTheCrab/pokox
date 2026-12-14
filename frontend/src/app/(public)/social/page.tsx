'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import type { FriendEntry } from '@/app/api/player/social/route';

export default function SocialPage() {
  const [authenticated, setAuthenticated] = useState(false);
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [search, setSearch] = useState('');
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
    <main style={{ maxWidth: 960, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.75rem', marginBottom: '1.25rem' }}>
        <h1 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800 }}>SOCIAL</h1>
        {authenticated && (
          <input
            type="search"
            value={search}
            onChange={(e) => setSearch(e.target.value)}
            placeholder="Filter friends..."
            aria-label="Filter friends"
            style={{
              width: 220,
              height: 34,
              padding: '0 0.85rem',
              borderRadius: 999,
              border: '1px solid var(--poko-border)',
              background: 'var(--poko-surface-elevated)',
              color: 'var(--poko-text)',
              fontSize: '0.8125rem',
            }}
          />
        )}
      </div>

      {loading ? (
        <section className="poko-card" style={{ padding: '2rem', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
          Loading…
        </section>
      ) : !authenticated ? (
        <section className="poko-card" style={{ padding: '2.5rem 1.25rem', textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.75rem' }}>
          <div style={{ color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
            Sign in to view friends and join their active PokoX sessions.
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : (
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
          <section className="poko-card" style={{ padding: '1rem' }}>
            <form onSubmit={handleAdd} style={{ display: 'flex', gap: '0.6rem', flexWrap: 'wrap' }}>
              <input
                type="text"
                required
                minLength={3}
                maxLength={32}
                value={newFriend}
                onChange={(e) => setNewFriend(e.target.value)}
                placeholder="Add friend by username..."
                style={{
                  flex: '1 1 200px',
                  height: 36,
                  padding: '0 0.85rem',
                  borderRadius: 8,
                  border: '1px solid var(--poko-border)',
                  background: 'var(--poko-surface-elevated)',
                  color: 'var(--poko-text)',
                  fontSize: '0.8125rem',
                }}
              />
              <button type="submit" className="poko-btn poko-btn-blue">
                Add Friend
              </button>
            </form>
            {error && <div style={{ marginTop: 8, fontSize: '0.75rem', color: '#fca5a5' }}>{error}</div>}
          </section>

          <section className="poko-card" style={{ padding: '1rem', display: 'flex', flexDirection: 'column', gap: '0.6rem' }}>
            {visibleFriends.length === 0 ? (
              <div style={{ padding: '1.25rem', textAlign: 'center', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
                No friends match your filter.
              </div>
            ) : (
              visibleFriends.map((friend) => (
                <div
                  key={friend.username}
                  style={{
                    display: 'flex',
                    justifyContent: 'space-between',
                    alignItems: 'center',
                    flexWrap: 'wrap',
                    gap: '0.75rem',
                    padding: '0.7rem 0.85rem',
                    borderRadius: 8,
                    background: 'var(--poko-surface-elevated)',
                    border: '1px solid var(--poko-border)',
                  }}
                >
                  <div>
                    <div style={{ fontWeight: 700, fontSize: '0.9rem' }}>{friend.username}</div>
                    <div style={{ fontSize: '0.75rem', color: friend.status === 'playing' ? '#22c55e' : 'var(--poko-text-muted)', marginTop: 2 }}>
                      {friend.status === 'playing'
                        ? `● Playing ${friend.gameTitle ?? friend.gameWord}`
                        : friend.status === 'online'
                          ? '● Online'
                          : 'Offline'}
                    </div>
                  </div>
                  <div style={{ display: 'flex', gap: '0.5rem' }}>
                    {friend.status === 'playing' && friend.gameWord && (
                      <Link href={`/games/${friend.gameWord}`} className="poko-btn poko-btn-green" style={{ height: 30, fontSize: '0.75rem' }}>
                        Join
                      </Link>
                    )}
                    <button type="button" onClick={() => handleRemove(friend.username)} className="poko-btn poko-btn-ghost" style={{ height: 30, fontSize: '0.75rem' }}>
                      Remove
                    </button>
                  </div>
                </div>
              ))
            )}
          </section>
        </div>
      )}
    </main>
  );
}
