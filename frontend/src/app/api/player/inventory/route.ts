import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { STORE_ITEMS } from '@/lib/data/store';
import { readWalletFromCookies, sealWalletCookie, WALLET_COOKIE_NAME } from '@/lib/player/wallet';

const INVENTORY_COOKIE_NAME = 'pokox_inventory';

interface InventoryState {
  ownedIds: string[];
  equippedIds: string[];
}

async function readInventory(): Promise<InventoryState> {
  const store = await cookies();
  const raw = store.get(INVENTORY_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<Partial<InventoryState>>(raw);
  if (!parsed) return { ownedIds: [], equippedIds: [] };
  return {
    ownedIds: Array.isArray(parsed.ownedIds) ? parsed.ownedIds : [],
    equippedIds: Array.isArray(parsed.equippedIds) ? parsed.equippedIds : [],
  };
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, ownedIds: [], equippedIds: [] });
  }
  const inv = await readInventory();
  return NextResponse.json({ authenticated: true, ...inv });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { action?: unknown; itemId?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const itemId = typeof body.itemId === 'string' ? body.itemId : '';
  const item = STORE_ITEMS.find((i) => i.id === itemId);
  if (!item) {
    return NextResponse.json({ error: 'Item not found.' }, { status: 404 });
  }

  const inv = await readInventory();
  const wallet = await readWalletFromCookies();

  if (body.action === 'acquire') {
    if (!inv.ownedIds.includes(item.id)) {
      if (wallet.balance < item.pricePokoins) {
        return NextResponse.json({ error: 'Insufficient Pokoins balance.' }, { status: 400 });
      }
      if (item.pricePokoins > 0) {
        wallet.balance -= item.pricePokoins;
        wallet.transactions = [
          {
            id: `buy-${item.id}-${Date.now()}`,
            label: `Store: ${item.name}`,
            delta: -item.pricePokoins,
            at: new Date().toISOString(),
          },
          ...wallet.transactions,
        ].slice(0, 20);
      }
      inv.ownedIds = [...inv.ownedIds, item.id];
    }
    if ((item.category === 'Accessories' || item.category === 'Clothing') && !inv.equippedIds.includes(item.id)) {
      inv.equippedIds = [...inv.equippedIds, item.id];
    }
  } else if (body.action === 'toggleEquip') {
    if (!inv.ownedIds.includes(item.id)) {
      return NextResponse.json({ error: 'You do not own this item.' }, { status: 403 });
    }
    if (inv.equippedIds.includes(item.id)) {
      inv.equippedIds = inv.equippedIds.filter((id) => id !== item.id);
    } else {
      inv.equippedIds = [...inv.equippedIds, item.id];
    }
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const res = NextResponse.json({
    ok: true,
    ownedIds: inv.ownedIds,
    equippedIds: inv.equippedIds,
    balance: wallet.balance,
  });

  res.cookies.set(INVENTORY_COOKIE_NAME, sealSignedJson(inv), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  res.cookies.set(WALLET_COOKIE_NAME, sealWalletCookie(wallet), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });

  return res;
}
