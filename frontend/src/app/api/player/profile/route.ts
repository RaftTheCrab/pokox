import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { listFriends, readAvatarColors, readInventory, readWallet } from '@/lib/server/store';
import { isPgConfigured, pgListFavoritesForUser } from '@/lib/server/bff-pg-store';
import { DEFAULT_AVATAR } from '@/lib/player/avatar';

const FAVORITES_COOKIE = 'pokox_favorites_v1';

async function readFavoriteCount(): Promise<number> {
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
 * Aggregated Profile BFF endpoint: replaces 4 separate browser round-trips
 * (/auth/session, /player/avatar, /player/inventory, /player/social) with one.
 */
export async function GET() {
  const session = await getServerSession();
  const ownerKey = session ? (session.uid ?? session.username) : null;
  const favoriteCount = ownerKey && isPgConfigured()
    ? (await pgListFavoritesForUser(ownerKey)).length
    : await readFavoriteCount();

  if (!session) {
    return NextResponse.json(
      {
        authenticated: false,
        username: null,
        colors: DEFAULT_AVATAR,
        balance: 0,
        ownedCount: 0,
        equippedIds: [],
        friendCount: 0,
        favoriteCount,
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const [colors, inventory, wallet, friends] = await Promise.all([
    readAvatarColors(session.username),
    readInventory(session.username),
    readWallet(session.username),
    listFriends(session.username),
  ]);

  return NextResponse.json(
    {
      authenticated: true,
      username: session.username,
      colors,
      balance: wallet.balance,
      ownedCount: inventory.ownedIds.length,
      equippedIds: inventory.equippedIds,
      friendCount: friends.length,
      favoriteCount,
    },
    { headers: privateNoStoreHeaders() },
  );
}
