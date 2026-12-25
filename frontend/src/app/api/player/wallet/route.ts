import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import { readWallet } from '@/lib/server/store';

interface UpstreamWallet {
  user_id: string;
  balance_pokoins: number;
  transactions?: Array<{ id: string; delta: number; reason: string; at: string }>;
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, balance: 0, transactions: [] },
      { headers: privateNoStoreHeaders() },
    );
  }

  const userId = session.uid ?? session.username;
  const upstream = await forwardToControlPlane<UpstreamWallet>(
    `/v1/wallet/${encodeURIComponent(userId)}`,
  );
  if (upstream.ok) {
    return NextResponse.json(
      {
        authenticated: true,
        balance: upstream.data.balance_pokoins,
        transactions: Array.isArray(upstream.data.transactions) ? upstream.data.transactions : [],
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const wallet = await readWallet(session.username);
  return NextResponse.json(
    {
      authenticated: true,
      balance: wallet.balance,
      transactions: wallet.transactions,
    },
    { headers: privateNoStoreHeaders() },
  );
}
