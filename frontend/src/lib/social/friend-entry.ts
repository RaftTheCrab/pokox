// Shared FriendEntry type + mapping to the worker presence vocabulary.
// Single source of truth: app/api/player/social/route.ts and social UI
// components all import from here.
import type { UserBadge } from '@/components/ui/BadgeIcon';
import type { AvatarColors } from '@/lib/player/avatar';

export interface FriendEntry {
  username: string;
  status: 'online' | 'playing' | 'offline';
  gameWord?: string;
  gameTitle?: string;
  avatarColors?: AvatarColors;
  badges?: UserBadge[];
}

export interface FriendRequestEntry {
  username: string;
  requestedAt: string;
  avatarColors?: AvatarColors;
  badges?: UserBadge[];
}

export type PlayerRelationship = 'self' | 'friends' | 'incoming' | 'outgoing' | 'none';

export interface PlayerSearchResult {
  username: string;
  relationship: PlayerRelationship;
  avatarColors?: AvatarColors;
  badges?: UserBadge[];
}

/** One row of the worker's GET /v1/presence response. */
export interface WorkerPresenceRow {
  user_id: string;
  state: 'online' | 'in-game';
  game_id: string | null;
  last_seen: number;
}

/** The signed friends cookie, written by /api/player/social and read here. */
export const SOCIAL_COOKIE_NAME = 'pokox_friends';

/**
 * Maps one friend against worker presence rows: presence wins when the
 * username matches (case-insensitive), otherwise the friend is offline.
 * In-game friends keep their game word in `gameWord`.
 */
export function mapFriendPresence(
  friend: FriendEntry,
  rows: readonly WorkerPresenceRow[],
): FriendEntry {
  const row = rows.find((r) => r.user_id.toLowerCase() === friend.username.toLowerCase());
  if (!row) return { ...friend, status: 'offline' };
  return {
    ...friend,
    status: row.state === 'in-game' ? 'playing' : 'online',
    gameWord: row.state === 'in-game' ? (row.game_id ?? friend.gameWord) : undefined,
  };
}
