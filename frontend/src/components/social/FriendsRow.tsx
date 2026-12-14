'use client';

import { useCallback, useEffect, useState } from 'react';

interface FriendEntry {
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
 * OD-1 D2: friends row driven by the existing /api/player/social API.
 * Empty / signed-out state renders the Add Friends tile only.
 */
export function FriendsRow() {
  const [friends, setFriends] = useState<FriendEntry[]>([]);
  const [loaded, setLoaded] = useState(false);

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
      {friends.map((friend) => (
        <div key={friend.username} className="friend-tile">
          <FriendAvatar friend={friend} />
          <span>{friend.username}</span>
        </div>
      ))}
      {loaded && friends.length === 0 ? null : null}
    </section>
  );
}
