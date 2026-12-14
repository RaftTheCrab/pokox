'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import type { WalletTx } from '@/lib/player/wallet';

export default function WalletPage() {
  const [authenticated, setAuthenticated] = useState(false);
  const [balance, setBalance] = useState(0);
  const [transactions, setTransactions] = useState<WalletTx[]>([]);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    fetch('/api/player/wallet', { cache: 'no-store' })
      .then((res) => res.json() as Promise<{ authenticated: boolean; balance: number; transactions: WalletTx[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setBalance(data.balance ?? 0);
        setTransactions(Array.isArray(data.transactions) ? data.transactions : []);
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  return (
    <main style={{ maxWidth: 960, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <h1 style={{ margin: '0 0 1rem', fontSize: '1.25rem', fontWeight: 800 }}>POKOINS WALLET</h1>

      <section className="poko-card" style={{ padding: '1.5rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem', marginBottom: '1.25rem' }}>
        <div style={{ display: 'flex', alignItems: 'center', gap: '1rem' }}>
          <img src="/images/branding/pokoin.png" alt="Pokoin" width={40} height={40} style={{ objectFit: 'contain' }} />
          <div>
            <div style={{ fontSize: '1.35rem', fontWeight: 800 }}>
              {loading ? 'Loading…' : `${balance} Pokoins`}
            </div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)' }}>
              Your Pokoins balance
            </div>
          </div>
        </div>

        {!loading && !authenticated && (
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In to View Balance
          </Link>
        )}
      </section>

      <section className="poko-card" style={{ padding: '1.25rem' }}>
        <h2 style={{ margin: '0 0 0.85rem', fontSize: '0.9375rem', fontWeight: 700 }}>Transaction History</h2>
        {transactions.length === 0 ? (
          <div style={{ color: 'var(--poko-text-muted)', fontSize: '0.8125rem' }}>
            No transactions yet.
          </div>
        ) : (
          <div style={{ display: 'flex', flexDirection: 'column', gap: '0.5rem' }}>
            {transactions.map((tx) => (
              <div
                key={tx.id}
                style={{
                  display: 'flex',
                  justifyContent: 'space-between',
                  alignItems: 'center',
                  padding: '0.65rem 0.75rem',
                  borderRadius: 6,
                  background: 'var(--poko-surface-elevated)',
                  border: '1px solid var(--poko-border)',
                  fontSize: '0.8125rem',
                }}
              >
                <div>
                  <div style={{ fontWeight: 600 }}>{tx.label}</div>
                  <div style={{ fontSize: '0.7rem', color: 'var(--poko-text-dim)' }}>
                    {new Date(tx.at).toLocaleString()}
                  </div>
                </div>
                <span style={{ fontWeight: 700, color: tx.delta >= 0 ? '#22c55e' : '#f87171' }}>
                  {tx.delta >= 0 ? `+${tx.delta}` : tx.delta} Pokoins
                </span>
              </div>
            ))}
          </div>
        )}
      </section>
    </main>
  );
}
