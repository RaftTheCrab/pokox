import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { DEFAULT_AVATAR } from '@/lib/player/avatar';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { listFriends, readAvatarColors, readInventory, readWallet } from '@/lib/server/store';
import { countUnreadForUser } from '@/lib/server/messages-store';
import {
  isPgConfigured,
  pgCountUnreadForUser,
  pgListFavoritesForUser,
} from '@/lib/server/bff-pg-store';

const FAVORITES_COOKIE = 'pokox_favorites_v1';

async function readGuestFavoriteCount(): Promise<number> {
  try {
    const jar = await cookies();
    const raw = jar.get(FAVORITES_COOKIE)?.value;
    if (!raw || raw.length > 4096) return 0;
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed) ? parsed.length : 0;
  } catch {
    return 0;
  }
}

/**
 * Aggregated mount-time read endpoint for the Web BFF.
 * Collapses session + avatar + balance + inventory summary + friends count +
 * favorites count + unread DM count into ONE Worker request per page load.
 */
export async function GET() {
  const session = await getServerSession();
  if (!session) {
    const favoriteCount = await readGuestFavoriteCount();
    return NextResponse.json(
      {
        authenticated: false,
        username: null,
        avatarColors: DEFAULT_AVATAR,
        balance: 0,
        ownedCount: 0,
        equippedIds: [],
        friendCount: 0,
        favoriteCount,
        unreadMessages: 0,
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const usePg = isPgConfigured();
  const ownerKey = session.uid ?? session.username;
  const [avatarColors, inventory, wallet, friends, favoriteCount, unreadMessages] = await Promise.all([
    readAvatarColors(session.username),
    readInventory(session.username),
    readWallet(session.username),
    listFriends(session.username),
    usePg ? pgListFavoritesForUser(ownerKey).then((f) => f.length) : readGuestFavoriteCount(),
    usePg ? pgCountUnreadForUser(session.username) : Promise.resolve(countUnreadForUser(session.username)),
  ]);

  return NextResponse.json(
    {
      authenticated: true,
      username: session.username,
      avatarColors,
      balance: wallet.balance,
      ownedCount: inventory.ownedIds.length,
      equippedIds: inventory.equippedIds,
      friendCount: friends.length,
      favoriteCount,
      unreadMessages,
    },
    { headers: privateNoStoreHeaders() },
  );
}
