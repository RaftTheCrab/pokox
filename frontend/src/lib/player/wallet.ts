import { cookies } from 'next/headers';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';

export const WALLET_COOKIE_NAME = 'pokox_wallet';
export const STARTER_BALANCE = 250;

export interface WalletTx {
  id: string;
  label: string;
  delta: number;
  at: string;
}

export interface WalletState {
  balance: number;
  transactions: WalletTx[];
}

export function getDefaultWallet(): WalletState {
  return {
    balance: STARTER_BALANCE,
    transactions: [
      {
        id: 'starter-grant',
        label: 'Starter Pokoins Grant',
        delta: STARTER_BALANCE,
        at: '2026-12-13T00:00:00.000Z',
      },
    ],
  };
}

export async function readWalletFromCookies(): Promise<WalletState> {
  const store = await cookies();
  const raw = store.get(WALLET_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<WalletState>(raw);
  if (parsed && typeof parsed.balance === 'number' && Array.isArray(parsed.transactions)) {
    return parsed;
  }
  return getDefaultWallet();
}

export function sealWalletCookie(wallet: WalletState): string {
  return sealSignedJson(wallet);
}
