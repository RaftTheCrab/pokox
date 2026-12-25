'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { SkeletonRows } from '@/components/ui/Skeleton';
import type { StudioApiKeyMeta } from '@/app/api/studio/keys/route';

// Exact scopes from server/publishing/developer_api_keys.hpp (ApiScope)
const SCOPE_OPTIONS = [
  {
    id: 'games:read',
    label: 'games:read',
    desc: 'Read game metadata and catalog status.',
  },
  {
    id: 'releases:read',
    label: 'releases:read',
    desc: 'Read submitted release status and version history.',
  },
  {
    id: 'releases:publish',
    label: 'releases:publish',
    desc: 'Upload and submit signed .pkx release bundles.',
  },
  {
    id: 'analytics:read',
    label: 'analytics:read',
    desc: 'Read game analytics and player metrics.',
  },
  {
    id: 'revenue:read',
    label: 'revenue:read',
    desc: 'Read creator revenue share reports (read-only).',
  },
  {
    id: 'webhooks:manage',
    label: 'webhooks:manage',
    desc: 'Configure publishing webhook endpoints.',
  },
] as const;

export default function StudioKeysPage() {
  const [authenticated, setAuthenticated] = useState(false);
  const [keys, setKeys] = useState<StudioApiKeyMeta[]>([]);
  const [creating, setCreating] = useState(false);
  const [label, setLabel] = useState('');
  const [selectedScopes, setSelectedScopes] = useState<string[]>(['games:read', 'releases:publish']);
  const [newSecret, setNewSecret] = useState<string | null>(null);
  const [copied, setCopied] = useState(false);
  const [confirmRevokeId, setConfirmRevokeId] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    fetch('/api/studio/keys', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; keys: StudioApiKeyMeta[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setKeys(Array.isArray(data.keys) ? data.keys : []);
      })
      .catch(() => { })
      .finally(() => setLoading(false));
  }, []);

  function toggleScope(scopeId: string) {
    setSelectedScopes((prev) => {
      if (prev.includes(scopeId)) {
        return prev.length > 1 ? prev.filter((s) => s !== scopeId) : prev;
      }
      return [...prev, scopeId];
    });
  }

  async function handleCreateKey(e: React.FormEvent) {
    e.preventDefault();
    setBusy(true);
    setError(null);
    setNewSecret(null);
    setCopied(false);
    try {
      const res = await fetch('/api/studio/keys', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ label, scopes: selectedScopes }),
      });
      const data = (await res.json()) as { error?: string; plaintextSecret?: string; keys?: StudioApiKeyMeta[] };
      if (!res.ok) {
        setError(data.error ?? 'Could not create API key.');
        return;
      }
      setLabel('');
      setCreating(false);
      setNewSecret(data.plaintextSecret ?? null);
      if (Array.isArray(data.keys)) setKeys(data.keys);
    } catch {
      setError('Network error while creating key.');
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
    setConfirmRevokeId(null);
  }

  async function handleCopySecret() {
    if (!newSecret) return;
    try {
      await navigator.clipboard.writeText(newSecret);
      setCopied(true);
      setTimeout(() => setCopied(false), 1800);
    } catch {
      // ignore
    }
  }

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <div>
          <h1 className="poko-page-title">Access Keys</h1>
          <p className="poko-page-subtitle">
            Manage API credentials for Poko Studio and CI publishing.
          </p>
        </div>

        {authenticated && (
          <button
            type="button"
            onClick={() => {
              setCreating((v) => !v);
              setError(null);
            }}
            className={creating ? 'poko-btn poko-btn-ghost' : 'poko-btn poko-btn-blue'}
            style={{ height: 34 }}
          >
            {creating ? 'Cancel' : 'Create API Key'}
          </button>
        )}
      </div>

      {loading ? (
        <SkeletonRows rows={3} label="Loading API keys" />
      ) : !authenticated ? (
        <section
          className="poko-card"
          style={{
            borderRadius: 8,
            padding: '1.5rem',
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            flexWrap: 'wrap',
            gap: '1rem',
          }}
        >
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.9rem' }}>
            <div
              aria-hidden="true"
              style={{
                width: 40,
                height: 40,
                borderRadius: 10,
                background: 'var(--poko-surface-elevated)',
                display: 'inline-flex',
                alignItems: 'center',
                justifyContent: 'center',
                color: 'var(--poko-text-muted)',
                flexShrink: 0,
              }}
            >
              <svg width={18} height={18} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.85} strokeLinecap="round" strokeLinejoin="round">
                <circle cx="8" cy="12" r="4" />
                <path d="M12 12h9" />
                <path d="M18 12v3" />
                <path d="M21 12v2" />
              </svg>
            </div>
            <div>
              <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Sign in to manage access keys</div>
              <div style={{ fontSize: '0.82rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                Create keys with selectable permissions for games, assets, and publishing.
              </div>
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
            Sign In
          </Link>
        </section>
      ) : (
        <>
          {newSecret && (
            <section
              role="status"
              className="poko-animate-in"
              style={{
                borderRadius: 8,
                padding: '1rem 1.25rem',
                background: 'rgba(16, 185, 129, 0.1)',
                border: '1px solid rgba(16, 185, 129, 0.28)',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.6rem',
              }}
            >
              <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: '0.5rem' }}>
                <span style={{ fontSize: '0.86rem', fontWeight: 700, color: 'var(--poko-green)' }}>
                  API key created — copy it now
                </span>
                <button
                  type="button"
                  onClick={() => setNewSecret(null)}
                  aria-label="Dismiss"
                  style={{ background: 'transparent', border: 0, color: 'var(--poko-text-muted)', cursor: 'pointer', fontSize: '1.1rem', lineHeight: 1 }}
                >
                  ×
                </button>
              </div>
              <div style={{ fontSize: '0.78rem', color: 'var(--poko-text-muted)' }}>
                This secret is shown only once. Store it in a secure environment variable.
              </div>
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap' }}>
                <code
                  style={{
                    flex: '1 1 260px',
                    padding: '0.5rem 0.7rem',
                    borderRadius: 8,
                    background: 'var(--poko-bg)',
                    border: '1px solid var(--poko-border-muted)',
                    fontSize: '0.8rem',
                    wordBreak: 'break-all',
                  }}
                >
                  {newSecret}
                </code>
                <button type="button" onClick={handleCopySecret} className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                  {copied ? 'Copied' : 'Copy'}
                </button>
              </div>
            </section>
          )}

          {creating && (
            <section className="poko-card poko-animate-in" style={{ borderRadius: 8, padding: '1.25rem 1.4rem' }}>
              <form onSubmit={handleCreateKey} style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
                <div>
                  <label htmlFor="key-label" style={{ display: 'block', fontSize: '0.8rem', fontWeight: 650, marginBottom: 6 }}>
                    Key name
                  </label>
                  <input
                    id="key-label"
                    type="text"
                    required
                    minLength={2}
                    maxLength={80}
                    className="poko-input"
                    value={label}
                    onChange={(e) => setLabel(e.target.value)}
                    placeholder="e.g. Studio Windows or GitHub Release CI"
                    style={{ width: '100%', maxWidth: 420, height: 36, fontSize: '0.84rem' }}
                  />
                </div>

                <div>
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: '0.5rem', marginBottom: 8 }}>
                    <span style={{ fontSize: '0.8rem', fontWeight: 650 }}>Permissions ({selectedScopes.length} selected)</span>
                    <div style={{ display: 'flex', gap: '0.4rem' }}>
                      <button
                        type="button"
                        onClick={() => setSelectedScopes(['games:read', 'releases:read', 'analytics:read', 'revenue:read'])}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 24, padding: '0 0.5rem', fontSize: '0.72rem' }}
                      >
                        Read-only
                      </button>
                      <button
                        type="button"
                        onClick={() => setSelectedScopes(SCOPE_OPTIONS.map((s) => s.id))}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 24, padding: '0 0.5rem', fontSize: '0.72rem' }}
                      >
                        Select all
                      </button>
                    </div>
                  </div>
                  <div
                    role="group"
                    aria-label="API key permissions"
                    style={{
                      display: 'grid',
                      gridTemplateColumns: 'repeat(auto-fit, minmax(230px, 1fr))',
                      gap: '0.5rem',
                    }}
                  >
                    {SCOPE_OPTIONS.map((scope) => {
                      const checked = selectedScopes.includes(scope.id);
                      return (
                        <button
                          key={scope.id}
                          type="button"
                          role="checkbox"
                          aria-checked={checked}
                          onClick={() => toggleScope(scope.id)}
                          className="poko-scope-option"
                        >
                          <span className="poko-scope-check" aria-hidden="true">
                            {checked && (
                              <svg width={11} height={11} viewBox="0 0 12 12" fill="none" stroke="currentColor" strokeWidth={2.2} strokeLinecap="round" strokeLinejoin="round">
                                <path d="M2.2 6.2 4.8 8.8 9.8 3.4" />
                              </svg>
                            )}
                          </span>
                          <div style={{ minWidth: 0 }}>
                            <code style={{ fontSize: '0.8rem', fontWeight: 700, color: 'var(--poko-text)' }}>
                              {scope.label}
                            </code>
                            <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)', marginTop: 2, lineHeight: 1.35 }}>
                              {scope.desc}
                            </div>
                          </div>
                        </button>
                      );
                    })}
                  </div>
                </div>

                {error && <div style={{ fontSize: '0.8rem', color: 'var(--poko-danger)' }}>{error}</div>}

                <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem' }}>
                  <button type="button" onClick={() => setCreating(false)} className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                    Cancel
                  </button>
                  <button type="submit" disabled={busy} className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                    {busy ? 'Generating...' : 'Generate Key'}
                  </button>
                </div>
              </form>
            </section>
          )}

          <section style={{ borderRadius: 8, background: 'var(--poko-surface)', overflow: 'hidden' }}>
            <div
              style={{
                padding: '0.8rem 1.25rem',
                borderBottom: '1px solid var(--poko-border-muted)',
                display: 'flex',
                alignItems: 'center',
                justifyContent: 'space-between',
                fontSize: '0.84rem',
                fontWeight: 700,
              }}
            >
              <span>Active Keys</span>
              <span style={{ fontSize: '0.76rem', fontWeight: 500, color: 'var(--poko-text-muted)', fontVariantNumeric: 'tabular-nums' }}>
                {keys.length} / 20
              </span>
            </div>

            {keys.length === 0 ? (
              <div style={{ padding: '2.25rem 1.25rem', textAlign: 'center', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                No active keys. Create a key to publish from Poko Studio.
              </div>
            ) : (
              keys.map((k) => {
                const confirming = confirmRevokeId === k.id;
                return (
                  <div key={k.id} className="settings-row">
                    <div style={{ minWidth: 0, display: 'flex', flexDirection: 'column', gap: 4 }}>
                      <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap' }}>
                        <span style={{ fontWeight: 700, fontSize: '0.88rem' }}>{k.label}</span>
                        <code style={{ fontSize: '0.74rem', color: 'var(--poko-text-dim)' }}>{k.prefix}</code>
                      </div>
                      <div style={{ display: 'flex', alignItems: 'center', gap: '0.35rem', flexWrap: 'wrap' }}>
                        {k.scopes.map((s) => (
                          <span
                            key={s}
                            style={{
                              padding: '0.12rem 0.45rem',
                              borderRadius: 999,
                              background: 'var(--poko-btn-secondary)',
                              color: 'var(--poko-text-muted)',
                              fontSize: '0.7rem',
                              fontFamily: 'monospace',
                              fontWeight: 600,
                            }}
                          >
                            {s}
                          </span>
                        ))}
                        <span style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)', marginLeft: 4 }}>
                          Created {new Date(k.createdAt).toLocaleDateString()}
                        </span>
                      </div>
                    </div>

                    <div style={{ display: 'flex', alignItems: 'center', gap: '0.4rem', flexShrink: 0 }}>
                      {confirming ? (
                        <>
                          <button
                            type="button"
                            onClick={() => setConfirmRevokeId(null)}
                            className="poko-btn poko-btn-ghost"
                            style={{ height: 30, fontSize: '0.74rem' }}
                          >
                            Cancel
                          </button>
                          <button
                            type="button"
                            onClick={() => handleRevoke(k.id)}
                            className="poko-btn"
                            style={{
                              height: 30,
                              fontSize: '0.74rem',
                              background: 'rgba(239, 68, 68, 0.16)',
                              color: 'var(--poko-danger)',
                              border: '1px solid rgba(239, 68, 68, 0.3)',
                            }}
                          >
                            Confirm
                          </button>
                        </>
                      ) : (
                        <button
                          type="button"
                          onClick={() => setConfirmRevokeId(k.id)}
                          className="poko-btn poko-btn-ghost"
                          style={{ height: 30, fontSize: '0.74rem', color: 'var(--poko-danger)' }}
                        >
                          Revoke
                        </button>
                      )}
                    </div>
                  </div>
                );
              })
            )}
          </section>
        </>
      )}

      <section
        style={{
          borderRadius: 8,
          padding: '0.95rem 1.25rem',
          background: 'var(--poko-surface)',
          border: '1px solid var(--poko-border-muted)',
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          flexWrap: 'wrap',
          gap: '0.75rem',
          fontSize: '0.79rem',
          color: 'var(--poko-text-muted)',
        }}
      >
        <span>Up to 20 active keys per account. Never commit keys to source control.</span>
        <Link href="/docs?topic=mute" style={{ color: 'var(--poko-text)', fontWeight: 600 }}>
          Publishing docs
        </Link>
      </section>
    </main>
  );
}
