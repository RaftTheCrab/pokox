'use client';

import Link from 'next/link';
import { useCallback, useEffect, useState } from 'react';
import { buildFriendMenu, type FriendMenuEntry } from '@/lib/social/friend-menu';

interface FriendEntry extends FriendMenuEntry {
  username: string;
  status: 'online' | 'playing' | 'offline';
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
 * OD-1 D2 friends row, upgraded in OD-2 D2: clicking a friend opens an
 * interaction menu (Join / Chat / View Profile) built from real data.
 * Empty / signed-out state renders the Add Friends tile only.
 */
export function FriendsRow() {
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [loaded, setLoaded] = useState(false);
  const [openMenu, setOpenMenu] = useState<string | null>(null);

  const load = useCallback(() => {
    fetch('/api/player/social', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; friends?: FriendEntry[] }>)
      .then((data) => {
        setFriends(data.authenticated && Array.isArray(data.friends) ? data.friends : []);
        setLoaded(true);
      })
      .catch(() => setLoaded(true));
  }, []);

  useEffect(() => {
    load();
    const onChange = () => load();
    window.addEventListener('pokox-state-changed', onChange);
    return () => window.removeEventListener('pokox-state-changed', onChange);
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
        const actions = buildFriendMenu(friend);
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
