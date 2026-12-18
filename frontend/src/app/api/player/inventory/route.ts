import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { STORE_ITEMS } from '@/lib/data/store';
import {
  purchaseItem,
  readInventory,
  readWallet,
  writeInventory,
} from '@/lib/server/store';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, ownedIds: [], equippedIds: [] });
  }
  const inv = await readInventory(session.username);
  return NextResponse.json({ authenticated: true, ...inv });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  // Economy tier (plan 27 §2.2): per user, IP fallback for signed-out callers.
  const limited = enforceRateLimit(req, 'economy', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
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

  const username = session.username;
  const autoEquip = item.category === 'Accessories' || item.category === 'Clothing';

  if (body.action === 'acquire') {
    // The whole purchase is one DB transaction in the store: balance check,
    // debit, ledger append, and inventory merge commit together or not at all.
    const outcome = await purchaseItem(username, item.id, item.name, item.pricePokoins, autoEquip);
    if (!outcome.ok) {
      return NextResponse.json({ error: 'Insufficient Pokoins balance.' }, { status: 400 });
    }
  } else if (body.action === 'toggleEquip') {
    const inv = await readInventory(username);
    if (!inv.ownedIds.includes(item.id)) {
      return NextResponse.json({ error: 'You do not own this item.' }, { status: 403 });
    }
    if (inv.equippedIds.includes(item.id)) {
      inv.equippedIds = inv.equippedIds.filter((id) => id !== item.id);
    } else {
      inv.equippedIds = [...inv.equippedIds, item.id];
    }
    await writeInventory(username, inv);
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const [inv, wallet] = await Promise.all([
    readInventory(username),
    readWallet(username),
  ]);
  return NextResponse.json({
    ok: true,
    ownedIds: inv.ownedIds,
    equippedIds: inv.equippedIds,
    balance: wallet.balance,
  });
}
