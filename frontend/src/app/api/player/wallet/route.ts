import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { readWallet } from '@/lib/server/store';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, balance: 0, transactions: [] });
  }
  const wallet = await readWallet(session.username);
  return NextResponse.json({
    authenticated: true,
    balance: wallet.balance,
    transactions: wallet.transactions,
  });
}
