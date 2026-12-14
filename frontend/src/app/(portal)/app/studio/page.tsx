'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import type { StudioApiKeyMeta } from '@/app/api/studio/keys/route';

const STUDIO_TABS = ['Home', 'Creations', 'Access Keys', 'Preflight', 'Analytics', 'Finances', 'Store', 'Learn', 'Updates'] as const;

export default function StudioPortalPage() {
  const [tab, setTab] = useState<(typeof STUDIO_TABS)[number]>('Home');
  const [authenticated, setAuthenticated] = useState(false);
  const [keys, setKeys] = useState<StudioApiKeyMeta[]>([]);
  const [label, setLabel] = useState('');
  const [newSecret, setNewSecret] = useState<string | null>(null);
  const [keyError, setKeyError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    fetch('/api/studio/keys', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; keys: StudioApiKeyMeta[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setKeys(Array.isArray(data.keys) ? data.keys : []);
      })
      .catch(() => {});
  }, []);

  async function handleCreateKey(e: React.FormEvent) {
    e.preventDefault();
    setBusy(true);
    setKeyError(null);
    setNewSecret(null);
    try {
      const res = await fetch('/api/studio/keys', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ label, scopes: ['games_read', 'publish_submit'] }),
      });
      const data = (await res.json()) as { error?: string; plaintextSecret?: string; keys?: StudioApiKeyMeta[] };
      if (!res.ok) {
        setKeyError(data.error ?? 'Could not create API key.');
        return;
      }
      setLabel('');
      setNewSecret(data.plaintextSecret ?? null);
      if (Array.isArray(data.keys)) setKeys(data.keys);
    } catch {
      setKeyError('Network error while creating key.');
    } finally {
      setBusy(false);
    }
  }

  async function handleRevoke(id: string) {
    const res = await fetch(`/api/studio/keys?id=${encodeURIComponent(id)}`, { method: 'DELETE' });
    const data = (await res.json()) as { keys?: StudioApiKeyMeta[] };
    if (res.ok && Array.isArray(data.keys)) {
      setKeys(data.keys);
    }
  }

  return (
    <main style={{ maxWidth: 1180, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '1rem', flexWrap: 'wrap', gap: '0.75rem' }}>
        <h1 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800 }}>CREATOR HUB</h1>
        <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap' }}>
          <Link href="/docs" className="poko-btn poko-btn-ghost">Mute Docs</Link>
          <Link href="/download" className="poko-btn poko-btn-green">Download Poko Studio</Link>
        </div>
      </div>

      <div style={{ display: 'flex', gap: '1.4rem', alignItems: 'flex-start' }}>
      <div
        role="tablist"
        aria-label="Creator Hub Sections"
        style={{
          display: 'flex',
          flexDirection: 'column',
          gap: '0.35rem',
          width: 190,
          flexShrink: 0,
          padding: 6,
          background: 'var(--poko-surface)',
          border: '1px solid var(--poko-border)',
          borderRadius: 10,
          position: 'sticky',
          top: 70,
        }}
      >
        {STUDIO_TABS.map((t) => {
          const active = tab === t;
          return (
            <button
              key={t}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setTab(t)}
              className="poko-btn"
              style={{
                height: 32,
                width: '100%',
                justifyContent: 'flex-start',
                padding: '0 0.9rem',
                borderRadius: 7,
                fontSize: '0.8125rem',
                background: active ? 'var(--poko-blue)' : 'transparent',
                color: active ? '#ffffff' : 'var(--poko-text-muted)',
                borderColor: 'transparent',
                boxShadow: 'none',
              }}
            >
              {t}
            </button>
          );
        })}
      </div>

      {tab === 'Home' && (
        <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(min(100%, 220px), 1fr))', gap: '1rem' }}>
          <section className="poko-card" style={{ padding: '1.25rem' }}>
            <div style={{ fontSize: '0.7rem', fontWeight: 700, color: 'var(--poko-text-dim)' }}>PUBLISHED WORLDS</div>
            <div style={{ fontSize: '1.5rem', fontWeight: 800, marginTop: 6 }}>0</div>
          </section>
          <section className="poko-card" style={{ padding: '1.25rem' }}>
            <div style={{ fontSize: '0.7rem', fontWeight: 700, color: 'var(--poko-text-dim)' }}>ACTIVE API KEYS</div>
            <div style={{ fontSize: '1.5rem', fontWeight: 800, marginTop: 6 }}>{keys.length}</div>
          </section>
          <section className="poko-card" style={{ padding: '1.25rem' }}>
            <div style={{ fontSize: '0.7rem', fontWeight: 700, color: 'var(--poko-text-dim)' }}>CREATOR POKOINS</div>
            <div style={{ fontSize: '1.5rem', fontWeight: 800, marginTop: 6 }}>0</div>
          </section>
        </div>
      )}

      {tab === 'Creations' && (
        <section className="poko-card" style={{ padding: '2rem 1.25rem', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
          No published games yet. Package a <code>.pkx</code> bundle in Poko Studio and submit it for automated preflight.
        </section>
      )}

      {tab === 'Analytics' && (
        <section className="poko-card" style={{ padding: '1.5rem', flex: 1 }}>
          <div style={{ fontWeight: 700 }}>Analytics</div>
          <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 6 }}>
            Coming soon - concurrent players and daily active users arrive with live hosting.
          </div>
        </section>
      )}

      {tab === 'Finances' && (
        <section className="poko-card" style={{ padding: '1.5rem', flex: 1 }}>
          <div style={{ fontWeight: 700 }}>Finances</div>
          <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 6 }}>
            Coming soon - creator revenue appears once payments exist. PokoX takes no payments today.
          </div>
        </section>
      )}

      {tab === 'Store' && (
        <section className="poko-card" style={{ padding: '1.5rem', flex: 1 }}>
          <div style={{ fontWeight: 700 }}>Store</div>
          <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 6 }}>Manage creator store items - coming soon.</div>
          <Link href="/store" className="poko-btn poko-btn-blue" style={{ marginTop: 10 }}>Browse the Store</Link>
        </section>
      )}

      {tab === 'Learn' && (
        <section className="poko-card" style={{ padding: '1.5rem', flex: 1 }}>
          <div style={{ fontWeight: 700 }}>Learn</div>
          <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 6 }}>Mute language and Poko Studio guides.</div>
          <Link href="/docs?topic=mute" className="poko-btn poko-btn-blue" style={{ marginTop: 10 }}>Open the Docs</Link>
        </section>
      )}

      {tab === 'Updates' && (
        <section className="poko-card" style={{ padding: '1.5rem', flex: 1 }}>
          <div style={{ fontWeight: 700 }}>Updates</div>
          <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 6 }}>
            Development is active on the web portal, native shells, and the Mute language. See the production roadmap for what ships next.
          </div>
        </section>
      )}

      {tab === 'Access Keys' && (
        <section className="poko-card" style={{ padding: '1.5rem', display: 'flex', flexDirection: 'column', gap: '1rem' }}>
          {!authenticated ? (
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem' }}>
              <div>
                <div style={{ fontWeight: 700 }}>Developer API Keys</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  Sign in to create and revoke scoped keys (<code>games_read</code>, <code>publish_submit</code>).
                </div>
              </div>
              <Link href="/login" className="poko-btn poko-btn-blue">Sign In to Manage Keys</Link>
            </div>
          ) : (
            <>
              <form onSubmit={handleCreateKey} style={{ display: 'flex', gap: '0.6rem', flexWrap: 'wrap' }}>
                <input
                  type="text"
                  required
                  minLength={2}
                  maxLength={40}
                  value={label}
                  onChange={(e) => setLabel(e.target.value)}
                  placeholder="Key label (e.g. Poko Studio Desktop)"
                  style={{
                    flex: '1 1 220px',
                    height: 36,
                    padding: '0 0.8rem',
                    borderRadius: 8,
                    border: '1px solid var(--poko-border)',
                    background: 'var(--poko-surface-elevated)',
                    color: 'var(--poko-text)',
                    fontSize: '0.8125rem',
                  }}
                />
                <button type="submit" disabled={busy} className="poko-btn poko-btn-blue">
                  {busy ? 'Creating…' : 'Generate Key'}
                </button>
              </form>

              {keyError && (
                <div style={{ fontSize: '0.8125rem', color: '#fca5a5' }}>{keyError}</div>
              )}

              {newSecret && (
                <div style={{ padding: '0.75rem', borderRadius: 8, background: 'var(--poko-surface-elevated)', border: '1px solid var(--poko-border)', fontSize: '0.8125rem' }}>
                  <div style={{ fontWeight: 700, marginBottom: 4 }}>Copy your new key (shown once):</div>
                  <code style={{ wordBreak: 'break-all' }}>{newSecret}</code>
                </div>
              )}

              {keys.length === 0 ? (
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)' }}>No API keys created yet.</div>
              ) : (
                <div style={{ display: 'flex', flexDirection: 'column', gap: '0.5rem' }}>
                  {keys.map((k) => (
                    <div
                      key={k.id}
                      style={{
                        display: 'flex',
                        justifyContent: 'space-between',
                        alignItems: 'center',
                        flexWrap: 'wrap',
                        gap: '0.75rem',
                        padding: '0.7rem 0.85rem',
                        borderRadius: 8,
                        background: 'var(--poko-surface-elevated)',
                        border: '1px solid var(--poko-border)',
                      }}
                    >
                      <div>
                        <div style={{ fontWeight: 700, fontSize: '0.875rem' }}>{k.label}</div>
                        <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)', fontFamily: 'monospace' }}>
                          {k.prefix} · {k.scopes.join(', ')}
                        </div>
                      </div>
                      <button type="button" onClick={() => handleRevoke(k.id)} className="poko-btn poko-btn-ghost" style={{ height: 30, fontSize: '0.75rem' }}>
                        Revoke
                      </button>
                    </div>
                  ))}
                </div>
              )}
            </>
          )}
        </section>
      )}

      {tab === 'Preflight' && (
        <section className="poko-card" style={{ padding: '1.5rem', fontSize: '0.875rem', color: 'var(--poko-text-muted)', lineHeight: 1.7 }}>
          <div style={{ fontWeight: 700, color: 'var(--poko-text)', marginBottom: '0.4rem' }}>Release Preflight Gates</div>
          <div>1. Mute determinism lint &amp; capability audit (<code>net</code>, <code>ui</code>, <code>storage</code>, <code>asset</code>, <code>physics</code>)</div>
          <div>2. <code>.pkB</code> state schema &amp; 1,000-tick sandbox verification</div>
          <div>3. Content-addressed <code>.pkx</code> SHA-256 manifest signature</div>
        </section>
      )}
      </div>
    </main>
  );
}
