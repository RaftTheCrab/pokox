import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { readWalletFromCookies } from '@/lib/player/wallet';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, balance: 0, transactions: [] });
  }
  const wallet = await readWalletFromCookies();
  return NextResponse.json({
    authenticated: true,
    balance: wallet.balance,
    transactions: wallet.transactions,
  });
}
