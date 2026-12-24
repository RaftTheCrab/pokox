'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { useSession } from '@/components/auth/SessionProvider';
import { SkeletonRows } from '@/components/ui/Skeleton';
import type { WalletTx } from '@/lib/player/wallet';

type TxFilter = 'summary' | 'incoming' | 'outgoing';
type DateRange = '30d' | 'all';

export default function WalletPage() {
  const { username } = useSession();
  const [authenticated, setAuthenticated] = useState(false);
  const [balance, setBalance] = useState(0);
  const [transactions, setTransactions] = useState<WalletTx[]>([]);
  const [filter, setFilter] = useState<TxFilter>('summary');
  const [range, setRange] = useState<DateRange>('30d');
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    fetch('/api/player/wallet', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; balance: number; transactions: WalletTx[] }>)
      .then((wallet) => {
        setAuthenticated(Boolean(wallet.authenticated));
        setBalance(wallet.balance ?? 0);
        setTransactions(Array.isArray(wallet.transactions) ? wallet.transactions : []);
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  const cutoff = Date.now() - 30 * 24 * 60 * 60 * 1000;
  const ranged = transactions.filter((tx) => {
    if (range === 'all') return true;
    const t = new Date(tx.at).getTime();
    return Number.isNaN(t) ? true : t >= cutoff;
  });

  const incomingTotal = ranged.filter((tx) => tx.delta > 0).reduce((sum, tx) => sum + tx.delta, 0);
  const outgoingTotal = ranged.filter((tx) => tx.delta < 0).reduce((sum, tx) => sum + Math.abs(tx.delta), 0);

  const visibleTx = ranged.filter((tx) => {
    if (filter === 'incoming') return tx.delta > 0;
    if (filter === 'outgoing') return tx.delta < 0;
    return true;
  });

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <div>
          <h1 className="poko-page-title">My Transactions</h1>
          {authenticated && (
            <div style={{ display: 'flex', alignItems: 'center', gap: '0.45rem', marginTop: 6, fontSize: '0.9rem', color: 'var(--poko-text-muted)' }}>
              {username && <span style={{ fontWeight: 600, color: 'var(--poko-text)' }}>{username}</span>}
              {username && <span>·</span>}
              <span>My Balance:</span>
              <img src="/images/branding/pokoin.png" alt="" width={16} height={16} style={{ objectFit: 'contain' }} />
              <strong style={{ color: 'var(--poko-text)', fontVariantNumeric: 'tabular-nums' }}>{balance}</strong>
            </div>
          )}
        </div>
        {authenticated && (
          <Link href="/store" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
            Marketplace
          </Link>
        )}
      </div>

      {loading ? (
        <SkeletonRows rows={3} label="Loading transactions" />
      ) : !authenticated ? (
        <section
          className="poko-card"
          style={{
            borderRadius: 14,
            padding: '2.25rem 1.5rem',
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            flexWrap: 'wrap',
            gap: '1rem',
          }}
        >
          <div>
            <div style={{ fontWeight: 700, fontSize: '0.98rem' }}>Sign in to view your transactions</div>
            <div style={{ fontSize: '0.82rem', color: 'var(--poko-text-muted)', marginTop: 3 }}>
              Track your Pokoins balance, purchases, and creator payouts.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : (
        <>
          <div style={{ display: 'flex', gap: '0.75rem', flexWrap: 'wrap' }}>
            <label style={{ display: 'flex', flexDirection: 'column', gap: 4, fontSize: '0.74rem', color: 'var(--poko-text-muted)' }}>
              <span>Type of Transaction</span>
              <select
                className="poko-select"
                value={filter}
                onChange={(e) => setFilter(e.target.value as TxFilter)}
                style={{ minWidth: 160 }}
              >
                <option value="summary">Summary</option>
                <option value="incoming">Incoming</option>
                <option value="outgoing">Outgoing</option>
              </select>
            </label>

            <label style={{ display: 'flex', flexDirection: 'column', gap: 4, fontSize: '0.74rem', color: 'var(--poko-text-muted)' }}>
              <span>Date Range</span>
              <select
                className="poko-select"
                value={range}
                onChange={(e) => setRange(e.target.value as DateRange)}
                style={{ minWidth: 150 }}
              >
                <option value="30d">Past 30 Days</option>
                <option value="all">All Time</option>
              </select>
            </label>
          </div>

          {filter === 'summary' ? (
            <section className="poko-card" style={{ borderRadius: 14, overflow: 'hidden' }}>
              <div style={{ padding: '0.85rem 1.25rem', borderBottom: '1px solid var(--poko-border-muted)', fontWeight: 700, fontSize: '0.92rem' }}>
                Incoming Pokoins
              </div>
              <div className="settings-row">
                <span style={{ fontSize: '0.86rem', color: 'var(--poko-text-muted)' }}>Total Received</span>
                <span style={{ fontSize: '0.88rem', fontWeight: 700, fontVariantNumeric: 'tabular-nums', color: '#34d399' }}>
                  +{incomingTotal}
                </span>
              </div>

              <div style={{ padding: '0.85rem 1.25rem', borderTop: '1px solid var(--poko-border-muted)', borderBottom: '1px solid var(--poko-border-muted)', fontWeight: 700, fontSize: '0.92rem' }}>
                Outgoing Pokoins
              </div>
              <div className="settings-row">
                <span style={{ fontSize: '0.86rem', color: 'var(--poko-text-muted)' }}>Purchases</span>
                <span style={{ fontSize: '0.88rem', fontWeight: 700, fontVariantNumeric: 'tabular-nums' }}>
                  {outgoingTotal}
                </span>
              </div>
            </section>
          ) : (
            <section className="poko-card" style={{ borderRadius: 14, overflow: 'hidden' }}>
              {visibleTx.length === 0 ? (
                <div style={{ padding: '2rem 1.25rem', color: 'var(--poko-text-muted)', fontSize: '0.84rem', textAlign: 'center' }}>
                  No {filter} transactions in this range.
                </div>
              ) : (
                <table className="poko-table">
                  <thead>
                    <tr>
                      <th>Description</th>
                      <th>Date</th>
                      <th className="right">Amount</th>
                    </tr>
                  </thead>
                  <tbody>
                    {visibleTx.map((tx) => (
                      <tr key={tx.id}>
                        <td style={{ fontWeight: 600 }}>{tx.label}</td>
                        <td style={{ color: 'var(--poko-text-muted)' }}>
                          {new Date(tx.at).toLocaleDateString()}
                        </td>
                        <td
                          className="right"
                          style={{ fontWeight: 700, fontVariantNumeric: 'tabular-nums', color: tx.delta >= 0 ? '#34d399' : '#fca5a5' }}
                        >
                          {tx.delta >= 0 ? `+${tx.delta}` : tx.delta} Pokoins
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              )}
            </section>
          )}
        </>
      )}
    </main>
  );
}
