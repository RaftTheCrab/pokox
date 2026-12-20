'use client';

import Link from 'next/link';
import { useCallback, useEffect, useState } from 'react';
import { buildFriendMenu, type FriendMenuEntry } from '@/lib/social/friend-menu';
import type { GameEntry } from '@/lib/data/catalog';
import { getSharedSessionWs, sessionWsUrl } from '@/lib/session-ws';

interface FriendEntry extends FriendMenuEntry {
  username: string;
  status: 'online' | 'playing' | 'offline';
  gameWord?: string;
  gameTitle?: string;
}

function FriendAvatar({ friend }: { friend: FriendEntry }) {
  return (
    <div className="friend-avatar" title={friend.gameTitle ?? friend.status}>
      <span aria-hidden="true">{friend.username.slice(0, 2).toUpperCase()}</span>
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

  const addFriend = async () => {
    const target = window.prompt('Add a friend by username:');
    if (!target) return;
    await fetch('/api/player/social', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'add', username: target }),
    });
    load();
  };

  return (
    <section className="friends-row" aria-label="Friends">
      <button type="button" className="friend-tile friend-add" onClick={addFriend}>
        <span className="friend-avatar friend-add-avatar" aria-hidden="true">
          +
        </span>
        <span>Add Friends</span>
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
              <span>{friend.username}</span>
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
      {loaded && friends.length === 0 ? null : null}
    </section>
  );
}
