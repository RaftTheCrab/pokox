'use client';

import Link from 'next/link';
import { useCallback, useEffect, useState } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { buildFriendMenu, type FriendMenuEntry } from '@/lib/social/friend-menu';
import type { GameEntry } from '@/lib/data/catalog';
import { getSharedSessionWs, sessionWsUrl } from '@/lib/session-ws';
import type { AvatarColors } from '@/lib/player/avatar';

interface FriendEntry extends FriendMenuEntry {
  username: string;
  status: 'online' | 'playing' | 'offline';
  gameWord?: string;
  gameTitle?: string;
  avatarColors?: AvatarColors;
}

function FriendAvatar({ friend }: { friend: FriendEntry }) {
  return (
    <div className="friend-avatar" title={friend.gameTitle ?? friend.status}>
      <PokoHeadshot
        size={88}
        headColor={friend.avatarColors?.head}
        torsoColor={friend.avatarColors?.torso}
        armsColor={friend.avatarColors?.arms}
        legsColor={friend.avatarColors?.legs}
        armLColor={friend.avatarColors?.armL}
        armRColor={friend.avatarColors?.armR}
        legLColor={friend.avatarColors?.legL}
        legRColor={friend.avatarColors?.legR}
        border="none"
      />
      <span className={`friend-status ${friend.status}`} aria-label={friend.status} />
    </div>
  );
}

/**
 * OD-1 D2 friends row, upgraded in OD-2 D2 with the interaction menu and in
 * OD-4 P3 D3 with live presence: statuses come from /api/player/presence
 * (the worker TTL table via D2's session-gated proxy), and the shared
 * session WebSocket republishes `pokox-state-changed` on every PRESENCE
 * push, so this row reloads in real time with no new refresh machinery.
 */
export function FriendsRow({ games }: { games: readonly GameEntry[] }) {
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [loaded, setLoaded] = useState(false);
  const [openMenu, setOpenMenu] = useState<string | null>(null);
  const [addModalOpen, setAddModalOpen] = useState(false);
  const [addUsername, setAddUsername] = useState('');
  const [addError, setAddError] = useState<string | null>(null);
  const [addSuccess, setAddSuccess] = useState<string | null>(null);
  const [adding, setAdding] = useState(false);

  const load = useCallback(() => {
    // Presence first (real statuses), social second (list + names); if
    // presence is down the social list still renders with its own statuses.
    Promise.all([
      fetch('/api/player/presence', { cache: 'no-store' })
        .then((r) => (r.ok ? (r.json() as Promise<{ friends?: FriendEntry[] }>) : null))
        .catch(() => null),
      fetch('/api/player/social', { cache: 'no-store' })
        .then((r) => (r.ok ? (r.json() as Promise<{ authenticated: boolean; friends?: FriendEntry[] }>) : null))
        .catch(() => null),
    ]).then(([presence, social]) => {
      if (social && social.authenticated && Array.isArray(social.friends)) {
        const byName = new Map(
          (presence?.friends ?? []).map((f) => [f.username.toLowerCase(), f]),
        );
        setFriends(
          social.friends.map((f) => {
            const live = byName.get(f.username.toLowerCase());
            return live ? { ...f, status: live.status, gameTitle: live.gameTitle ?? live.gameWord ?? f.gameTitle } : f;
          }),
        );
      } else if (presence && Array.isArray(presence.friends)) {
        setFriends(presence.friends);
      } else {
        setFriends([]);
      }
      setLoaded(true);
    });
  }, []);

  useEffect(() => {
    load();
    const onChange = () => load();
    window.addEventListener('pokox-state-changed', onChange);
    const url = sessionWsUrl();
    let dispose: (() => void) | undefined;
    if (url) {
      const shared = getSharedSessionWs(url, () =>
        fetch('/api/auth/session', { cache: 'no-store' })
          .then((r) => r.json() as Promise<{ authenticated?: boolean; user?: { username?: string } | null }>)
          .then((data) => (data.authenticated && data.user?.username ? data.user.username : '')),
      );
      dispose = shared.subscribe({});
    }
    return () => {
      window.removeEventListener('pokox-state-changed', onChange);
      dispose?.();
    };
  }, [load]);

  useEffect(() => {
    if (!openMenu) return;
    const close = () => setOpenMenu(null);
    window.addEventListener('click', close);
    return () => window.removeEventListener('click', close);
  }, [openMenu]);

  useEffect(() => {
    if (!addModalOpen) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setAddModalOpen(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [addModalOpen]);

  const submitAddFriend = async (e: React.FormEvent) => {
    e.preventDefault();
    const target = addUsername.trim();
    if (!target) return;
    setAdding(true);
    setAddError(null);
    try {
      const res = await fetch('/api/player/social', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'request', username: target }),
      });
      const data = (await res.json().catch(() => ({}))) as { error?: string; status?: string };
      if (!res.ok) {
        setAddError(data.error ?? 'Could not send friend request.');
        return;
      }
      setAddUsername('');
      setAddSuccess(
        data.status === 'accepted'
          ? `You are now friends with ${target}.`
          : `Friend request sent to ${target}.`,
      );
      window.dispatchEvent(new Event('pokox-state-changed'));
      load();
      window.setTimeout(() => {
        setAddModalOpen(false);
        setAddSuccess(null);
      }, 1200);
    } catch {
      setAddError('Network error. Try again.');
    } finally {
      setAdding(false);
    }
  };

  return (
    <section className="friends-section" aria-label="Friends">
      <div className="poko-section-head">
        <h2>Friends{friends.length > 0 ? ` (${friends.length})` : ''}</h2>
        <Link href="/social" className="poko-section-link">
          See all
        </Link>
      </div>
      <div className="friends-row">
        <button
          type="button"
          className="friend-tile friend-add"
          onClick={() => {
            setAddError(null);
            setAddSuccess(null);
            setAddUsername('');
            setAddModalOpen(true);
          }}
        >
          <span className="friend-avatar friend-add-avatar" aria-hidden="true">
            <svg width={22} height={22} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={2} strokeLinecap="round" strokeLinejoin="round">
              <path d="M12 5v14" />
              <path d="M5 12h14" />
            </svg>
          </span>
          <span className="friend-name">Add Friends</span>
        </button>
        {friends.map((friend) => {
          const actions = buildFriendMenu(friend, games);
          const open = openMenu === friend.username;
          return (
            <div key={friend.username} className="friend-tile-wrap">
              <button
                type="button"
                className="friend-tile friend-tile-button"
                onClick={(event) => {
                  event.stopPropagation();
                  setOpenMenu(open ? null : friend.username);
                }}
                aria-haspopup="menu"
                aria-expanded={open}
                title={friend.gameTitle ?? friend.status}
              >
                <FriendAvatar friend={friend} />
                <span className="friend-name">{friend.username}</span>
                {friend.status === 'playing' && friend.gameTitle && (
                  <span className="friend-sub">{friend.gameTitle}</span>
                )}
              </button>
              {open && (
                <div className="friend-menu" role="menu" aria-label={`${friend.username} actions`} onClick={(event) => event.stopPropagation()}>
                  {actions.map((action) =>
                    action.enabled ? (
                      <Link key={action.key} href={action.href} role="menuitem" onClick={() => setOpenMenu(null)}>
                        {action.label}
                      </Link>
                    ) : (
                      <button key={action.key} type="button" role="menuitem" disabled title="Not available yet">
                        {action.label}
                      </button>
                    ),
                  )}
                </div>
              )}
            </div>
          );
        })}
      </div>

      {addModalOpen && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Add Friend"
          onClick={() => setAddModalOpen(false)}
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
            className="poko-card poko-animate-in"
            onClick={(e) => e.stopPropagation()}
            style={{
              width: '100%',
              maxWidth: 380,
              borderRadius: 12,
              padding: '1.25rem',
              background: 'var(--poko-surface-hover)',
              border: '1px solid var(--poko-border)',
              boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.85rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h3 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>Add Friend</h3>
              <button
                type="button"
                aria-label="Close"
                onClick={() => setAddModalOpen(false)}
                className="poko-icon-btn"
              >
                ×
              </button>
            </div>
            <form onSubmit={submitAddFriend} style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
              <input
                type="text"
                autoFocus
                required
                minLength={3}
                maxLength={32}
                value={addUsername}
                onChange={(e) => setAddUsername(e.target.value)}
                placeholder="Username"
                aria-label="Friend username"
                className="poko-input"
                style={{ width: '100%' }}
              />
              {addError && (
                <div role="alert" style={{ fontSize: '0.8rem', color: 'var(--poko-danger)' }}>
                  {addError}
                </div>
              )}
              {addSuccess && (
                <div role="status" style={{ fontSize: '0.8rem', color: 'var(--poko-green)' }}>
                  {addSuccess}
                </div>
              )}
              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem' }}>
                <button type="button" onClick={() => setAddModalOpen(false)} className="poko-btn poko-btn-ghost">
                  Cancel
                </button>
                <button type="submit" disabled={adding} className="poko-btn poko-btn-blue">
                  {adding ? 'Sending...' : 'Send Request'}
                </button>
              </div>
            </form>
          </div>
        </div>
      )}
    </section>
  );
}
