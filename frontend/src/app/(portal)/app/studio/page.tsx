'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import type { StudioApiKeyMeta } from '@/app/api/studio/keys/route';
import { SkeletonBanner } from '@/components/ui/Skeleton';

const CREATIONS_TABS = ['Experiences', 'Avatar Items', 'Development Items', 'Communities'] as const;
type CreationsTab = (typeof CREATIONS_TABS)[number];

interface DraftExperience {
  id: string;
  name: string;
  genre: string;
  visibility: 'public' | 'private';
  description: string;
  updatedAt: string;
  visits: number;
}

interface CommunityRow {
  id: string;
  name: string;
  description: string;
  owner: string;
  members: number;
  joined: boolean;
  iconUrl?: string;
}

const GENRES = ['Action', 'Adventure', 'Obby', 'Roleplay', 'Simulator', 'Shooter', 'Social', 'Survival'] as const;

export default function StudioHomePage() {
  const [tab, setTab] = useState<CreationsTab>('Experiences');
  const [authenticated, setAuthenticated] = useState(false);
  const [keys, setKeys] = useState<StudioApiKeyMeta[]>([]);
  const [communities, setCommunities] = useState<CommunityRow[]>([]);
  const [drafts, setDrafts] = useState<DraftExperience[]>([]);
  const [loading, setLoading] = useState(true);
  const [controlPlane, setControlPlane] = useState<'Operational' | 'Offline' | 'Checking'>('Checking');

  // Toolbar state
  const [search, setSearch] = useState('');
  const [visibilityFilter, setVisibilityFilter] = useState<'all' | 'public' | 'private'>('all');

  // Create modal state
  const [createOpen, setCreateOpen] = useState(false);
  const [expName, setExpName] = useState('');
  const [expGenre, setExpGenre] = useState<string>('Adventure');
  const [expVisibility, setExpVisibility] = useState<'public' | 'private'>('private');
  const [expDesc, setExpDesc] = useState('');
  const [createError, setCreateError] = useState<string | null>(null);

  useEffect(() => {
    Promise.all([
      fetch('/api/studio/keys', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ authenticated: boolean; keys: StudioApiKeyMeta[] }>)
        .catch(() => ({ authenticated: false, keys: [] })),
      fetch('/api/status', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ controlPlane?: 'Operational' | 'Offline' }>)
        .catch(() => ({ controlPlane: 'Offline' as const })),
      fetch('/api/communities', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ communities?: CommunityRow[] }>)
        .catch(() => ({ communities: [] })),
      fetch('/api/studio/experiences', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ experiences?: DraftExperience[] }>)
        .catch(() => ({ experiences: [] })),
    ])
      .then(([keysData, statusData, commData, expData]) => {
        setAuthenticated(Boolean(keysData.authenticated));
        setKeys(Array.isArray(keysData.keys) ? keysData.keys : []);
        setControlPlane(statusData.controlPlane === 'Operational' ? 'Operational' : 'Offline');
        setCommunities(Array.isArray(commData.communities) ? commData.communities : []);
        setDrafts(Array.isArray(expData.experiences) ? expData.experiences : []);
      })
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    if (!createOpen) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setCreateOpen(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [createOpen]);

  async function handleCreateExperience(e: React.FormEvent) {
    e.preventDefault();
    const trimmed = expName.trim();
    if (trimmed.length < 3 || trimmed.length > 50) {
      setCreateError('Experience name must be 3–50 characters.');
      return;
    }
    setCreateError(null);
    try {
      const res = await fetch('/api/studio/experiences', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          name: trimmed,
          genre: expGenre,
          visibility: expVisibility,
          description: expDesc.trim(),
        }),
      });
      const data = (await res.json()) as { error?: string; experiences?: DraftExperience[] };
      if (!res.ok) {
        setCreateError(data.error ?? 'Could not create experience.');
        return;
      }
      if (Array.isArray(data.experiences)) setDrafts(data.experiences);
      setExpName('');
      setExpDesc('');
      setExpVisibility('private');
      setCreateOpen(false);
      setTab('Experiences');
    } catch {
      setCreateError('Network error. Try again.');
    }
  }

  async function handleToggleVisibility(id: string) {
    const current = drafts.find((d) => d.id === id);
    if (!current) return;
    const nextVisibility = current.visibility === 'public' ? 'private' : 'public';
    const res = await fetch('/api/studio/experiences', {
      method: 'PATCH',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ id, visibility: nextVisibility }),
    });
    const data = (await res.json()) as { experiences?: DraftExperience[] };
    if (res.ok && Array.isArray(data.experiences)) setDrafts(data.experiences);
  }

  async function handleDeleteDraft(id: string) {
    const res = await fetch(`/api/studio/experiences?id=${encodeURIComponent(id)}`, {
      method: 'DELETE',
    });
    const data = (await res.json()) as { experiences?: DraftExperience[] };
    if (res.ok && Array.isArray(data.experiences)) setDrafts(data.experiences);
  }

  const visibleDrafts = drafts.filter((d) => {
    if (visibilityFilter !== 'all' && d.visibility !== visibilityFilter) return false;
    const q = search.trim().toLowerCase();
    return !q || d.name.toLowerCase().includes(q) || d.genre.toLowerCase().includes(q);
  });

  const joinedCommunities = communities.filter((c) => c.joined);
  const totalVisits = drafts.reduce((sum, d) => sum + d.visits, 0);

  return (
    <main
      className="poko-page"
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: '1.35rem',
        paddingBottom: '5.5rem',
        minWidth: 0,
      }}
    >
      {/* Header matching Roblox Creator Hub */}
      <div className="poko-page-header" style={{ marginBottom: 0, flexWrap: 'wrap', gap: '0.75rem' }}>
        <div style={{ minWidth: 0 }}>
          <h1 className="poko-page-title">Creations</h1>
          <p className="poko-page-subtitle" style={{ marginTop: 2 }}>
            Manage experiences, avatar items, releases, and API access.
          </p>
        </div>
        <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap' }}>
          <Link href="/app/studio/analytics" className="poko-btn poko-btn-ghost" style={{ height: 36 }}>
            Analytics
          </Link>
          <Link href="/app/studio/keys" className="poko-btn poko-btn-ghost" style={{ height: 36 }}>
            Access Keys
          </Link>
          {authenticated && (
            <button
              type="button"
              onClick={() => {
                setCreateError(null);
                setCreateOpen(true);
              }}
              className="poko-btn poko-btn-blue"
              style={{ height: 36 }}
            >
              + Create Experience
            </button>
          )}
        </div>
      </div>

      {/* KPI overview strip */}
      <div
        style={{
          display: 'grid',
          gridTemplateColumns: 'repeat(auto-fit, minmax(175px, 1fr))',
          gap: '0.75rem',
        }}
      >
        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', border: '1px solid var(--poko-border-muted)', padding: '1rem 1.15rem' }}>
          <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Experiences</div>
          <div style={{ fontSize: '1.65rem', fontWeight: 800, marginTop: 4, fontVariantNumeric: 'tabular-nums' }}>
            {drafts.length}
          </div>
        </div>
        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', border: '1px solid var(--poko-border-muted)', padding: '1rem 1.15rem' }}>
          <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Total Visits</div>
          <div style={{ fontSize: '1.65rem', fontWeight: 800, marginTop: 4, fontVariantNumeric: 'tabular-nums' }}>
            {totalVisits.toLocaleString()}
          </div>
        </div>
        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', border: '1px solid var(--poko-border-muted)', padding: '1rem 1.15rem' }}>
          <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Active API Keys</div>
          <div style={{ fontSize: '1.65rem', fontWeight: 800, marginTop: 4, fontVariantNumeric: 'tabular-nums' }}>
            {keys.length}
          </div>
        </div>
        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', border: '1px solid var(--poko-border-muted)', padding: '1rem 1.15rem' }}>
          <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Publishing API</div>
          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              gap: '0.45rem',
              fontSize: '1.05rem',
              fontWeight: 700,
              marginTop: 10,
              color: controlPlane === 'Operational' ? 'var(--poko-green)' : 'var(--poko-text-muted)',
            }}
          >
            <span
              aria-hidden="true"
              style={{
                width: 8,
                height: 8,
                borderRadius: '50%',
                background: controlPlane === 'Operational' ? 'var(--poko-green)' : 'var(--poko-text-dim)',
              }}
            />
            {controlPlane}
          </div>
        </div>
      </div>

      {/* Creations Tabs */}
      <div className="poko-tabs" role="tablist" aria-label="Creations sections" style={{ marginBottom: 0 }}>
        {CREATIONS_TABS.map((t) => {
          const active = tab === t;
          return (
            <button
              key={t}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setTab(t)}
              className={active ? 'poko-tab active' : 'poko-tab'}
            >
              {t}
            </button>
          );
        })}
      </div>

      {loading ? (
        <SkeletonBanner label="Loading creator hub" />
      ) : !authenticated ? (
        <div
          style={{
            borderRadius: 8,
            background: 'var(--poko-surface)',
            padding: '1.6rem',
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            flexWrap: 'wrap',
            gap: '1rem',
          }}
        >
          <div style={{ minWidth: 0 }}>
            <div style={{ fontWeight: 700, fontSize: '0.98rem' }}>Sign in to Creator Hub</div>
            <div style={{ fontSize: '0.84rem', color: 'var(--poko-text-muted)', marginTop: 3 }}>
              Create experiences, manage releases, and issue scoped Studio API keys.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </div>
      ) : tab === 'Experiences' ? (
        <section style={{ display: 'flex', flexDirection: 'column', gap: '1rem', minWidth: 0 }}>
          {/* Search + Visibility Filter bar */}
          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'space-between',
              flexWrap: 'wrap',
              gap: '0.65rem',
            }}
          >
            <div style={{ position: 'relative', flex: '1 1 240px', maxWidth: 360 }}>
              <svg
                width={14}
                height={14}
                viewBox="0 0 24 24"
                fill="none"
                stroke="currentColor"
                strokeWidth={2}
                strokeLinecap="round"
                strokeLinejoin="round"
                aria-hidden="true"
                style={{ position: 'absolute', left: 11, top: '50%', transform: 'translateY(-50%)', opacity: 0.55 }}
              >
                <circle cx="11" cy="11" r="7" />
                <path d="m20 20-3.5-3.5" />
              </svg>
              <input
                type="search"
                value={search}
                onChange={(e) => setSearch(e.target.value)}
                placeholder="Search experiences"
                aria-label="Search experiences"
                className="poko-input"
                style={{ width: '100%', height: 36, paddingLeft: 34, fontSize: '0.82rem' }}
              />
            </div>

            <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap' }}>
              <select
                value={visibilityFilter}
                onChange={(e) => setVisibilityFilter(e.target.value as 'all' | 'public' | 'private')}
                aria-label="Filter by visibility"
                className="poko-select"
                style={{ height: 36, fontSize: '0.8rem' }}
              >
                <option value="all">All Visibility</option>
                <option value="public">Public</option>
                <option value="private">Private</option>
              </select>
            </div>
          </div>

          {visibleDrafts.length === 0 ? (
            <div
              style={{
                borderRadius: 8,
                background: 'var(--poko-surface)',
                padding: '3rem 1.5rem',
                textAlign: 'center',
                display: 'flex',
                flexDirection: 'column',
                alignItems: 'center',
                gap: '0.6rem',
              }}
            >
              <div
                aria-hidden="true"
                style={{
                  width: 52,
                  height: 52,
                  borderRadius: 12,
                  background: 'var(--poko-surface-elevated)',
                  display: 'inline-flex',
                  alignItems: 'center',
                  justifyContent: 'center',
                  color: 'var(--poko-text-muted)',
                  marginBottom: 4,
                }}
              >
                <svg width={24} height={24} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.8} strokeLinecap="round" strokeLinejoin="round">
                  <rect x="3" y="3" width="18" height="18" rx="3" />
                  <path d="M12 8v8" />
                  <path d="M8 12h8" />
                </svg>
              </div>
              <div style={{ fontWeight: 700, fontSize: '1rem' }}>
                {drafts.length === 0 ? 'No experiences yet' : 'No matching experiences'}
              </div>
              <div style={{ fontSize: '0.84rem', color: 'var(--poko-text-muted)', maxWidth: 380 }}>
                {drafts.length === 0
                  ? 'Create an experience draft here or publish a signed .pkx bundle using a scoped Studio API key.'
                  : 'Try adjusting your search or visibility filter.'}
              </div>
              {drafts.length === 0 && (
                <button
                  type="button"
                  onClick={() => setCreateOpen(true)}
                  className="poko-btn poko-btn-blue"
                  style={{ marginTop: 6 }}
                >
                  Create Experience
                </button>
              )}
            </div>
          ) : (
            <div
              style={{
                display: 'grid',
                gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))',
                gap: '0.9rem',
              }}
            >
              {visibleDrafts.map((exp) => (
                <article
                  key={exp.id}
                  style={{
                    borderRadius: 8,
                    background: 'var(--poko-surface)',
                    overflow: 'hidden',
                    display: 'flex',
                    flexDirection: 'column',
                    minWidth: 0,
                  }}
                >
                  {/* 16:9 placeholder artwork banner */}
                  <div
                    style={{
                      position: 'relative',
                      aspectRatio: '16 / 9',
                      background: 'linear-gradient(135deg, #1e2436 0%, #273257 55%, #171a22 100%)',
                      display: 'flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                    }}
                  >
                    <span
                      style={{
                        fontSize: '0.82rem',
                        fontWeight: 700,
                        letterSpacing: '0.06em',
                        color: 'rgba(255,255,255,0.45)',
                        textTransform: 'uppercase',
                      }}
                    >
                      {exp.genre}
                    </span>
                    <span
                      style={{
                        position: 'absolute',
                        top: 8,
                        right: 8,
                        padding: '0.18rem 0.5rem',
                        borderRadius: 999,
                        fontSize: '0.68rem',
                        fontWeight: 700,
                        textTransform: 'capitalize',
                        background: exp.visibility === 'public' ? 'rgba(0, 176, 111, 0.22)' : 'rgba(0, 0, 0, 0.55)',
                        color: exp.visibility === 'public' ? 'var(--poko-green)' : '#e2e8f0',
                      }}
                    >
                      {exp.visibility}
                    </span>
                  </div>

                  <div style={{ padding: '0.85rem 1rem', display: 'flex', flexDirection: 'column', gap: '0.45rem', flex: 1, minWidth: 0 }}>
                    <div style={{ fontWeight: 700, fontSize: '0.94rem', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {exp.name}
                    </div>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                      {exp.visits.toLocaleString()} visits · Updated {new Date(exp.updatedAt).toLocaleDateString()}
                    </div>
                    {exp.description && (
                      <div style={{ fontSize: '0.78rem', color: 'var(--poko-text-muted)', overflowWrap: 'anywhere', lineHeight: 1.4 }}>
                        {exp.description}
                      </div>
                    )}
                    <div style={{ display: 'flex', gap: '0.4rem', marginTop: 'auto', paddingTop: '0.5rem', flexWrap: 'wrap' }}>
                      <button
                        type="button"
                        onClick={() => handleToggleVisibility(exp.id)}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 28, fontSize: '0.74rem', padding: '0 0.65rem', flex: 1 }}
                      >
                        Make {exp.visibility === 'public' ? 'Private' : 'Public'}
                      </button>
                      <button
                        type="button"
                        onClick={() => handleDeleteDraft(exp.id)}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 28, fontSize: '0.74rem', padding: '0 0.65rem', color: 'var(--poko-danger)' }}
                      >
                        Delete
                      </button>
                    </div>
                  </div>
                </article>
              ))}
            </div>
          )}
        </section>
      ) : tab === 'Avatar Items' ? (
        <div
          style={{
            borderRadius: 8,
            background: 'var(--poko-surface)',
            padding: '2.75rem 1.5rem',
            textAlign: 'center',
            display: 'flex',
            flexDirection: 'column',
            alignItems: 'center',
            gap: '0.6rem',
          }}
        >
          <div style={{ fontWeight: 700, fontSize: '0.98rem' }}>No avatar items uploaded yet</div>
          <div style={{ fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Accessories, clothing, and emotes published to the Marketplace will appear here.
          </div>
          <Link href="/store" className="poko-btn poko-btn-ghost" style={{ marginTop: 4 }}>
            Open Marketplace
          </Link>
        </div>
      ) : tab === 'Development Items' ? (
        <div
          style={{
            borderRadius: 8,
            background: 'var(--poko-surface)',
            padding: '2.75rem 1.5rem',
            textAlign: 'center',
            display: 'flex',
            flexDirection: 'column',
            alignItems: 'center',
            gap: '0.6rem',
          }}
        >
          <div style={{ fontWeight: 700, fontSize: '0.98rem' }}>Creator Store & Assets</div>
          <div style={{ fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Manage reusable models, audio, prefabs, and materials for your experiences.
          </div>
          <Link href="/app/studio/assets" className="poko-btn poko-btn-blue" style={{ marginTop: 4 }}>
            Open Creator Store
          </Link>
        </div>
      ) : (
        <section style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          {joinedCommunities.length === 0 ? (
            <div
              style={{
                borderRadius: 8,
                background: 'var(--poko-surface)',
                padding: '2.75rem 1.5rem',
                textAlign: 'center',
                display: 'flex',
                flexDirection: 'column',
                alignItems: 'center',
                gap: '0.6rem',
              }}
            >
              <div style={{ fontWeight: 700, fontSize: '0.98rem' }}>No communities yet</div>
              <div style={{ fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                Join or create a community to collaborate on experiences and manage roles.
              </div>
              <Link href="/communities" className="poko-btn poko-btn-blue" style={{ marginTop: 4 }}>
                Browse Communities
              </Link>
            </div>
          ) : (
            <div
              style={{
                display: 'grid',
                gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))',
                gap: '0.75rem',
              }}
            >
              {joinedCommunities.map((c) => (
                <Link
                  key={c.id}
                  href={`/communities/${c.id}`}
                  style={{
                    borderRadius: 8,
                    background: 'var(--poko-surface)',
                    padding: '1rem 1.1rem',
                    textDecoration: 'none',
                    color: 'var(--poko-text)',
                    display: 'flex',
                    alignItems: 'center',
                    gap: '0.85rem',
                    minWidth: 0,
                  }}
                >
                  <div
                    aria-hidden="true"
                    style={{
                      width: 48,
                      height: 48,
                      borderRadius: 8,
                      background: 'var(--poko-surface-elevated)',
                      display: 'inline-flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      fontWeight: 800,
                      fontSize: '0.95rem',
                      flexShrink: 0,
                      overflow: 'hidden',
                    }}
                  >
                    {c.iconUrl ? (
                      <img
                        src={c.iconUrl}
                        alt=""
                        width={48}
                        height={48}
                        style={{ width: '100%', height: '100%', objectFit: 'cover', display: 'block' }}
                      />
                    ) : (
                      c.name.slice(0, 2).toUpperCase()
                    )}
                  </div>
                  <div style={{ minWidth: 0, flex: 1 }}>
                    <div style={{ fontWeight: 700, fontSize: '0.92rem', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {c.name}
                    </div>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)' }}>
                      {c.members} {c.members === 1 ? 'member' : 'members'} · Owner: {c.owner}
                    </div>
                  </div>
                </Link>
              ))}
            </div>
          )}
        </section>
      )}

      {/* Workspace quick links */}
      <section aria-label="Workspace tools" style={{ marginTop: '0.25rem' }}>
        <div className="poko-section-head">
          <h2>Developer Tools</h2>
        </div>
        <div className="creator-quick-grid">
          <Link href="/app/studio/analytics" className="creator-quick-card" style={{ borderRadius: 8 }}>
            <strong>Analytics</strong>
            <span>Visits, retention, CCU, and revenue.</span>
          </Link>
          <Link href="/app/studio/assets" className="creator-quick-card" style={{ borderRadius: 8 }}>
            <strong>Creator Store</strong>
            <span>Models, audio, prefabs, and materials.</span>
          </Link>
          <Link href="/app/studio/releases" className="creator-quick-card" style={{ borderRadius: 8 }}>
            <strong>Releases</strong>
            <span>Signed .pkx bundles and client builds.</span>
          </Link>
          <Link href="/app/studio/keys" className="creator-quick-card" style={{ borderRadius: 8 }}>
            <strong>Access Keys</strong>
            <span>Scoped API keys for Studio & CI.</span>
          </Link>
        </div>
      </section>

      {/* Create Experience Modal */}
      {createOpen && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Create Experience"
          onClick={() => setCreateOpen(false)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1200,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
            background: 'rgba(0, 0, 0, 0.58)',
            backdropFilter: 'blur(4px)',
          }}
        >
          <div
            className="poko-animate-in"
            onClick={(e) => e.stopPropagation()}
            style={{
              width: '100%',
              maxWidth: 460,
              borderRadius: 12,
              background: 'var(--poko-surface-hover)',
              border: '1px solid var(--poko-border)',
              boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
              padding: '1.35rem',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.9rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h2 style={{ margin: 0, fontSize: '1.08rem', fontWeight: 700 }}>Create Experience</h2>
              <button type="button" aria-label="Close" onClick={() => setCreateOpen(false)} className="poko-icon-btn">
                ×
              </button>
            </div>
            <form onSubmit={handleCreateExperience} style={{ display: 'flex', flexDirection: 'column', gap: '0.8rem' }}>
              <div>
                <label htmlFor="exp-name" style={{ display: 'block', fontSize: '0.75rem', fontWeight: 600, color: 'var(--poko-text-muted)', marginBottom: 4 }}>
                  Name *
                </label>
                <input
                  id="exp-name"
                  type="text"
                  autoFocus
                  required
                  minLength={3}
                  maxLength={50}
                  value={expName}
                  onChange={(e) => setExpName(e.target.value)}
                  placeholder="My Awesome Experience"
                  className="poko-input"
                  style={{ width: '100%' }}
                />
              </div>
              <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: '0.65rem' }}>
                <div>
                  <label htmlFor="exp-genre" style={{ display: 'block', fontSize: '0.75rem', fontWeight: 600, color: 'var(--poko-text-muted)', marginBottom: 4 }}>
                    Genre
                  </label>
                  <select id="exp-genre" value={expGenre} onChange={(e) => setExpGenre(e.target.value)} className="poko-select" style={{ width: '100%', height: 38 }}>
                    {GENRES.map((g) => (
                      <option key={g} value={g}>{g}</option>
                    ))}
                  </select>
                </div>
                <div>
                  <label htmlFor="exp-vis" style={{ display: 'block', fontSize: '0.75rem', fontWeight: 600, color: 'var(--poko-text-muted)', marginBottom: 4 }}>
                    Visibility
                  </label>
                  <select id="exp-vis" value={expVisibility} onChange={(e) => setExpVisibility(e.target.value as 'public' | 'private')} className="poko-select" style={{ width: '100%', height: 38 }}>
                    <option value="private">Private</option>
                    <option value="public">Public</option>
                  </select>
                </div>
              </div>
              <div>
                <label htmlFor="exp-desc" style={{ display: 'block', fontSize: '0.75rem', fontWeight: 600, color: 'var(--poko-text-muted)', marginBottom: 4 }}>
                  Description (optional)
                </label>
                <textarea
                  id="exp-desc"
                  rows={3}
                  maxLength={300}
                  value={expDesc}
                  onChange={(e) => setExpDesc(e.target.value)}
                  placeholder="Tell players what your experience is about..."
                  className="poko-input"
                  style={{ width: '100%', padding: '0.6rem 0.75rem', resize: 'vertical', boxSizing: 'border-box' }}
                />
              </div>
              {createError && (
                <div role="alert" style={{ fontSize: '0.78rem', color: 'var(--poko-danger)' }}>
                  {createError}
                </div>
              )}
              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem', marginTop: 4 }}>
                <button type="button" onClick={() => setCreateOpen(false)} className="poko-btn poko-btn-ghost">
                  Cancel
                </button>
                <button type="submit" className="poko-btn poko-btn-blue">
                  Create Draft
                </button>
              </div>
            </form>
          </div>
        </div>
      )}
    </main>
  );
}
