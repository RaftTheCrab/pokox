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
  type PurchaseRefusal,
} from '@/lib/server/store';

/** GAME-08/C1 refusal codes → HTTP status + user-facing message (routes own
 * HTTP; the store owns the refusal ladder). */
function purchaseRefusalResponse(error: PurchaseRefusal | undefined): [number, string] {
  switch (error) {
    case 'already_owned':
      return [409, 'You already own this item.'];
    case 'not_cosmetic':
      return [400, 'Only cosmetics can be purchased.'];
    case 'grants_power':
      return [400, 'Gameplay items cannot be purchased with Pokoins.'];
    case 'bad_price':
      return [400, 'This item cannot be purchased.'];
    case 'missing_developer':
      return [500, 'Item is missing a creator account.'];
    case 'unknown_item':
      return [404, 'Item not found.'];
    case 'insufficient':
    default:
      return [400, 'Insufficient Pokoins balance.'];
  }
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, ownedIds: [], equippedIds: [] });
  }
  const inv = await readInventory(session.username);
  return NextResponse.json({ authenticated: true, ...inv });
}

const MAX_INVENTORY_BODY_BYTES = 16_384;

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

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body' }, { status: 400 });
  }
  if (raw.length > MAX_INVENTORY_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large' }, { status: 413 });
  }

  let body: { action?: unknown; itemId?: unknown; orderId?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const itemId = typeof body.itemId === 'string' ? body.itemId : '';
  const item = STORE_ITEMS.find((i) => i.id === itemId);
  if (!item) {
    return NextResponse.json({ error: 'Item not found.' }, { status: 404 });
  }
  // Stable order id across client retries (ECO-02): a retried acquire with the
  // same orderId posts once and returns the original outcome. P6 D5 (P2-5):
  // the id becomes the ledger's idem key — bounded, and an over-long value is
  // refused rather than silently treated as absent (a silent drop would break
  // the retry-idempotency the field exists for).
  const orderIdRaw = typeof body.orderId === 'string' ? body.orderId.trim() : '';
  const orderId = orderIdRaw.length > 0 ? orderIdRaw : undefined;
  if (orderIdRaw.length > 64) {
    return NextResponse.json({ error: 'orderId is too long.' }, { status: 400 });
  }

  const username = session.username;
  const autoEquip = item.category === 'Accessories' || item.category === 'Clothing';

  if (body.action === 'acquire') {
    // One SERIALIZABLE DB transaction in the store: catalogue validation,
    // refusal ladder, ledger post, and the equip merge commit together or
    // not at all.
    const outcome = await purchaseItem(username, item.id, autoEquip, orderId);
    if (!outcome.ok) {
      const [status, message] = purchaseRefusalResponse(outcome.error);
      return NextResponse.json({ error: message }, { status });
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
