import type { GameEntry } from '@/lib/data/catalog';

export interface FriendMenuEntry {
  username: string;
  status: 'online' | 'playing' | 'offline';
  gameTitle?: string;
}

export interface FriendMenuAction {
  key: 'join' | 'chat' | 'profile';
  label: string;
  href: string;
  /** Join is only offered when the friend's game maps to a real catalog entry. */
  enabled: boolean;
}

/**
 * OD-2 D2: friend interaction menu actions, built from real data only.
 * Join deep-links to the friend's game page when gameTitle matches a
 * catalog entry; otherwise it is disabled rather than faked. Chat links
 * to the social surface; View Profile to the avatar/profile page.
 */
export function buildFriendMenu(friend: FriendMenuEntry, catalogGames: readonly GameEntry[]): FriendMenuAction[] {
  const catalogGame =
    friend.gameTitle !== undefined
      ? catalogGames.find((game) => game.title === friend.gameTitle)
      : undefined;

  return [
    {
      key: 'join',
      label: friend.gameTitle ? `Join ${friend.gameTitle}` : 'Join',
      href: catalogGame ? `/games/${catalogGame.word}` : '#',
      enabled: Boolean(catalogGame),
    },
    { key: 'chat', label: 'Chat', href: '/messages', enabled: true },
    { key: 'profile', label: 'View Profile', href: `/users/${encodeURIComponent(friend.username)}`, enabled: true },
  ];
}
