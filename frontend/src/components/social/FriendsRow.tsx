'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';

interface FriendItem {
  username: string;
  status?: 'online' | 'playing' | 'offline';
  gameTitle?: string;
}

export function FriendsRow() {
  const [authenticated, setAuthenticated] = useState(false);
  const [friends, setFriends] = useState<FriendItem[]>([]);
  const [loaded, setLoaded] = useState(false);

  useEffect(() => {
    fetch('/api/player/social', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated?: boolean; friends?: FriendItem[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setFriends(Array.isArray(data.friends) ? data.friends : []);
      })
      .catch(() => {})
      .finally(() => setLoaded(true));
  }, []);

  if (!loaded || !authenticated) {
    return null;
  }

  return (
    <section aria-label="Friends">
      <div className="poko-section-head">
        <h2>Friends ({friends.length})</h2>
        <Link href="/social" className="poko-section-link">
          See all
        </Link>
      </div>

      <div
        style={{
          display: 'flex',
          gap: '0.85rem',
          overflowX: 'auto',
          paddingBottom: '0.25rem',
          scrollbarWidth: 'none',
        }}
      >
        {/* Add Friends tile FIRST on the list */}
        <Link
          href="/social"
          aria-label="Add Friends"
          style={{
            width: 90,
            flexShrink: 0,
            display: 'flex',
            flexDirection: 'column',
            alignItems: 'center',
            gap: '0.45rem',
            textDecoration: 'none',
            color: 'var(--poko-text)',
          }}
        >
          <span
            style={{
              width: 78,
              height: 78,
              borderRadius: '50%',
              background: 'var(--poko-surface-elevated)',
              border: '1px solid var(--poko-border)',
              display: 'inline-flex',
              alignItems: 'center',
              justifyContent: 'center',
              color: 'var(--poko-text)',
            }}
          >
            <svg width={28} height={28} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.85} strokeLinecap="round" aria-hidden="true">
              <path d="M12 5v14" />
              <path d="M5 12h14" />
            </svg>
          </span>
          <span style={{ fontSize: '0.76rem', fontWeight: 600, whiteSpace: 'nowrap', color: 'var(--poko-text-muted)' }}>
            Add Friends
          </span>
        </Link>

        {friends.map((friend) => (
          <Link
            key={friend.username}
            href="/social"
            style={{
              width: 90,
              flexShrink: 0,
              display: 'flex',
              flexDirection: 'column',
              alignItems: 'center',
              gap: '0.45rem',
              textDecoration: 'none',
              color: 'var(--poko-text)',
            }}
          >
            <span
              style={{
                position: 'relative',
                width: 78,
                height: 78,
                borderRadius: '50%',
                background: 'var(--poko-surface-elevated)',
                border: '1px solid var(--poko-border-muted)',
                display: 'inline-flex',
                alignItems: 'center',
                justifyContent: 'center',
                fontWeight: 700,
                fontSize: '0.92rem',
              }}
            >
              {friend.username.slice(0, 2).toUpperCase()}
              {friend.status && friend.status !== 'offline' && (
                <span
                  aria-label={friend.status}
                  style={{
                    position: 'absolute',
                    right: 2,
                    bottom: 2,
                    width: 14,
                    height: 14,
                    borderRadius: '50%',
                    background: friend.status === 'playing' ? '#10b981' : '#335fff',
                    border: '2.5px solid var(--poko-bg)',
                  }}
                />
              )}
            </span>
            <span
              style={{
                fontSize: '0.75rem',
                fontWeight: 600,
                maxWidth: '100%',
                overflow: 'hidden',
                textOverflow: 'ellipsis',
                whiteSpace: 'nowrap',
              }}
            >
              {friend.username}
            </span>
          </Link>
        ))}
      </div>
    </section>
  );
}
