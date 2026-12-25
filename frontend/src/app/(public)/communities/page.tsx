'use client';

import Link from 'next/link';
import { useEffect, useRef, useState } from 'react';
import { SkeletonCards } from '@/components/ui/Skeleton';
import type { CommunityEntry } from '@/app/api/communities/route';

const MAX_ICON_BYTES = 2 * 1024 * 1024; // 2 MB
const MIN_ICON_PX = 128;
const MAX_ICON_PX = 2048;
const ALLOWED_ICON_TYPES = new Set(['image/png', 'image/jpeg', 'image/webp']);
const ICONS_STORAGE_KEY = 'pokox_community_icons_v1';

function readStoredIcons(): Record<string, string> {
  try {
    const raw = localStorage.getItem(ICONS_STORAGE_KEY);
    if (!raw) return {};
    const parsed = JSON.parse(raw);
    return parsed && typeof parsed === 'object' ? (parsed as Record<string, string>) : {};
  } catch {
    return {};
  }
}

function saveStoredIcons(next: Record<string, string>) {
  try {
    localStorage.setItem(ICONS_STORAGE_KEY, JSON.stringify(next));
  } catch {
    // quota exceeded or storage unavailable
  }
}

export default function CommunitiesPage() {
  const [tab, setTab] = useState<'all' | 'joined'>('all');
  const [search, setSearch] = useState('');
  const [authenticated, setAuthenticated] = useState(false);
  const [communities, setCommunities] = useState<CommunityEntry[]>([]);
  const [creating, setCreating] = useState(false);
  const [submitting, setSubmitting] = useState(false);
  const [name, setName] = useState('');
  const [description, setDescription] = useState('');
  const [iconPreview, setIconPreview] = useState<string | null>(null);
  const [iconFile, setIconFile] = useState<File | null>(null);
  const [iconError, setIconError] = useState<string | null>(null);
  const [localIcons, setLocalIcons] = useState<Record<string, string>>({});
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const fileInputRef = useRef<HTMLInputElement | null>(null);

  useEffect(() => {
    setLocalIcons(readStoredIcons());
    fetch('/api/communities', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated?: boolean; communities?: CommunityEntry[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setCommunities(Array.isArray(data.communities) ? data.communities : []);
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    if (!creating) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') closeCreateModal();
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [creating]);

  function resetCreateForm() {
    setName('');
    setDescription('');
    setIconFile(null);
    setIconError(null);
    setError(null);
    if (iconPreview) {
      URL.revokeObjectURL(iconPreview);
      setIconPreview(null);
    }
    if (fileInputRef.current) fileInputRef.current.value = '';
  }

  function closeCreateModal() {
    setCreating(false);
    resetCreateForm();
  }

  function handleIconChange(e: React.ChangeEvent<HTMLInputElement>) {
    const file = e.target.files?.[0];
    setIconError(null);
    if (!file) return;

    if (!ALLOWED_ICON_TYPES.has(file.type)) {
      setIconError('Use a PNG, JPG, or WebP image.');
      e.target.value = '';
      return;
    }
    if (file.size > MAX_ICON_BYTES) {
      setIconError('Image must be 2 MB or smaller.');
      e.target.value = '';
      return;
    }

    const objectUrl = URL.createObjectURL(file);
    const img = new Image();
    img.onload = () => {
      if (img.naturalWidth < MIN_ICON_PX || img.naturalHeight < MIN_ICON_PX) {
        URL.revokeObjectURL(objectUrl);
        setIconError(`Image must be at least ${MIN_ICON_PX}×${MIN_ICON_PX}px.`);
        if (fileInputRef.current) fileInputRef.current.value = '';
        return;
      }
      if (img.naturalWidth > MAX_ICON_PX || img.naturalHeight > MAX_ICON_PX) {
        URL.revokeObjectURL(objectUrl);
        setIconError(`Image must be ${MAX_ICON_PX}×${MAX_ICON_PX}px or smaller.`);
        if (fileInputRef.current) fileInputRef.current.value = '';
        return;
      }
      if (iconPreview) URL.revokeObjectURL(iconPreview);
      setIconFile(file);
      setIconPreview(objectUrl);
    };
    img.onerror = () => {
      URL.revokeObjectURL(objectUrl);
      setIconError('Could not read that image file.');
      if (fileInputRef.current) fileInputRef.current.value = '';
    };
    img.src = objectUrl;
  }

  function removeIcon() {
    if (iconPreview) URL.revokeObjectURL(iconPreview);
    setIconPreview(null);
    setIconFile(null);
    setIconError(null);
    if (fileInputRef.current) fileInputRef.current.value = '';
  }

  async function handleCreate(e: React.FormEvent) {
    e.preventDefault();
    if (submitting || name.trim().length < 3) return;
    setError(null);
    setSubmitting(true);
    try {
      let iconDataUrl: string | undefined;
      if (iconFile) {
        iconDataUrl = await new Promise<string | undefined>((resolve) => {
          const reader = new FileReader();
          reader.onload = () => resolve(typeof reader.result === 'string' ? reader.result : undefined);
          reader.onerror = () => resolve(undefined);
          reader.readAsDataURL(iconFile);
        });
      }
      const res = await fetch('/api/communities', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          action: 'create',
          name: name.trim(),
          description: description.trim(),
          iconUrl: iconDataUrl,
        }),
      });
      const data = (await res.json()) as { error?: string; communities?: CommunityEntry[] };
      if (!res.ok) {
        setError(data.error ?? 'Could not create community.');
        return;
      }
      if (Array.isArray(data.communities)) {
        if (iconDataUrl && data.communities[0]) {
          const createdId = data.communities[0].id;
          setLocalIcons((prev) => {
            const next = { ...prev, [createdId]: iconDataUrl };
            saveStoredIcons(next);
            return next;
          });
        }
        setCommunities(data.communities);
      }
      closeCreateModal();
    } catch {
      setError('Network error. Try again.');
    } finally {
      setSubmitting(false);
    }
  }

  async function handleMembership(id: string, joined: boolean) {
    const res = await fetch('/api/communities', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: joined ? 'leave' : 'join', id }),
    });
    const data = (await res.json()) as { communities?: CommunityEntry[] };
    if (res.ok && Array.isArray(data.communities)) setCommunities(data.communities);
  }

  const q = search.trim().toLowerCase();
  const visible = communities.filter((c) => {
    const matchesTab = tab === 'all' || c.joined;
    const matchesQuery = !q || c.name.toLowerCase().includes(q) || c.description.toLowerCase().includes(q);
    return matchesTab && matchesQuery;
  });

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.15rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Communities</h1>
        {authenticated && (
          <button
            type="button"
            onClick={() => {
              resetCreateForm();
              setCreating(true);
            }}
            className="poko-btn poko-btn-blue"
          >
            Create Community
          </button>
        )}
      </div>

      {creating && authenticated && (
        <div
          role="dialog"
          aria-modal="true"
          aria-labelledby="create-community-title"
          onClick={closeCreateModal}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1200,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
            background: 'rgba(0, 0, 0, 0.55)',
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
              gap: '1rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h2 id="create-community-title" style={{ margin: 0, fontSize: '1.15rem', fontWeight: 700 }}>
                Create Community
              </h2>
              <button
                type="button"
                aria-label="Close"
                onClick={closeCreateModal}
                className="poko-icon-btn"
              >
                ×
              </button>
            </div>

            <form onSubmit={handleCreate} style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
              {/* Icon upload row */}
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.9rem' }}>
                <button
                  type="button"
                  onClick={() => fileInputRef.current?.click()}
                  aria-label={iconPreview ? 'Change community icon' : 'Upload community icon'}
                  style={{
                    width: 84,
                    height: 84,
                    borderRadius: 8,
                    border: iconPreview ? 'none' : '1.5px dashed var(--poko-border-hover)',
                    background: 'var(--poko-surface)',
                    color: 'var(--poko-text-muted)',
                    overflow: 'hidden',
                    display: 'inline-flex',
                    flexDirection: 'column',
                    alignItems: 'center',
                    justifyContent: 'center',
                    gap: 4,
                    cursor: 'pointer',
                    flexShrink: 0,
                    padding: 0,
                  }}
                >
                  {iconPreview ? (
                    <img
                      src={iconPreview}
                      alt="Community icon preview"
                      style={{ width: '100%', height: '100%', objectFit: 'cover', display: 'block' }}
                    />
                  ) : (
                    <>
                      <svg width={20} height={20} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.85} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
                        <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
                        <polyline points="17 8 12 3 7 8" />
                        <line x1="12" y1="3" x2="12" y2="15" />
                      </svg>
                      <span style={{ fontSize: '0.68rem', fontWeight: 600 }}>Icon</span>
                    </>
                  )}
                </button>

                <input
                  ref={fileInputRef}
                  type="file"
                  accept="image/png,image/jpeg,image/webp"
                  onChange={handleIconChange}
                  className="sr-only"
                  aria-label="Community icon file"
                />

                <div style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem', minWidth: 0 }}>
                  <div style={{ display: 'flex', gap: '0.45rem', flexWrap: 'wrap' }}>
                    <button
                      type="button"
                      onClick={() => fileInputRef.current?.click()}
                      className="poko-btn poko-btn-ghost"
                      style={{ height: 32, fontSize: '0.8rem' }}
                    >
                      {iconPreview ? 'Change Icon' : 'Upload Icon'}
                    </button>
                    {iconPreview && (
                      <button
                        type="button"
                        onClick={removeIcon}
                        className="poko-btn poko-btn-ghost"
                        style={{ height: 32, fontSize: '0.8rem', color: 'var(--poko-danger)' }}
                      >
                        Remove
                      </button>
                    )}
                  </div>
                  <div style={{ fontSize: '0.74rem', color: 'var(--poko-text-dim)', lineHeight: 1.35 }}>
                    PNG, JPG, or WebP · Max 2 MB · {MIN_ICON_PX}–{MAX_ICON_PX}px
                  </div>
                  {iconFile && (
                    <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-muted)', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {iconFile.name} ({Math.max(1, Math.round(iconFile.size / 1024))} KB)
                    </div>
                  )}
                  {iconError && (
                    <div role="alert" style={{ fontSize: '0.76rem', color: 'var(--poko-danger)' }}>
                      {iconError}
                    </div>
                  )}
                </div>
              </div>

              {/* Name field */}
              <div style={{ display: 'flex', flexDirection: 'column', gap: 5 }}>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                  <label htmlFor="community-name" style={{ fontSize: '0.82rem', fontWeight: 600 }}>
                    Name
                  </label>
                  <span style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)', fontVariantNumeric: 'tabular-nums' }}>
                    {name.length} / 50
                  </span>
                </div>
                <input
                  id="community-name"
                  name="communityName"
                  type="text"
                  autoFocus
                  required
                  minLength={3}
                  maxLength={50}
                  value={name}
                  onChange={(e) => setName(e.target.value)}
                  placeholder="Community name"
                  className="poko-input"
                  style={{ width: '100%' }}
                />
              </div>

              {/* Description field */}
              <div style={{ display: 'flex', flexDirection: 'column', gap: 5 }}>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                  <label htmlFor="community-description" style={{ fontSize: '0.82rem', fontWeight: 600 }}>
                    Description (optional)
                  </label>
                  <span style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)', fontVariantNumeric: 'tabular-nums' }}>
                    {description.length} / 200
                  </span>
                </div>
                <textarea
                  id="community-description"
                  name="communityDescription"
                  rows={3}
                  maxLength={200}
                  value={description}
                  onChange={(e) => setDescription(e.target.value)}
                  placeholder="What is this community about?"
                  className="poko-input"
                  style={{ width: '100%', height: 'auto', padding: '0.6rem 0.8rem', resize: 'vertical' }}
                />
              </div>

              {error && (
                <div role="alert" style={{ fontSize: '0.8rem', color: 'var(--poko-danger)' }}>
                  {error}
                </div>
              )}

              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem', paddingTop: '0.25rem' }}>
                <button type="button" onClick={closeCreateModal} className="poko-btn poko-btn-ghost">
                  Cancel
                </button>
                <button
                  type="submit"
                  disabled={submitting || name.trim().length < 3}
                  className="poko-btn poko-btn-blue"
                >
                  {submitting ? 'Creating...' : 'Create Community'}
                </button>
              </div>
            </form>
          </div>
        </div>
      )}

      <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flexWrap: 'wrap' }}>
        <div style={{ position: 'relative', flex: '1 1 240px', maxWidth: 380 }}>
          <svg
            width={15}
            height={15}
            viewBox="0 0 24 24"
            fill="none"
            stroke="currentColor"
            strokeWidth={2}
            strokeLinecap="round"
            strokeLinejoin="round"
            aria-hidden="true"
            style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.55, pointerEvents: 'none' }}
          >
            <circle cx="11" cy="11" r="7" />
            <path d="m20 20-3.5-3.5" />
          </svg>
          <input
            id="communities-search"
            name="communitiesSearch"
            type="search"
            value={search}
            onChange={(e) => setSearch(e.target.value)}
            placeholder="Search communities"
            aria-label="Search communities"
            className="poko-input"
            style={{ width: '100%', height: 36, paddingLeft: 36, fontSize: '0.82rem' }}
          />
        </div>
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Communities filter" style={{ marginBottom: 0 }}>
        {([
          ['all', 'All'],
          ['joined', 'Joined'],
        ] as const).map(([id, label]) => (
          <button
            key={id}
            type="button"
            role="tab"
            aria-selected={tab === id}
            onClick={() => setTab(id)}
            className={tab === id ? 'poko-tab active' : 'poko-tab'}
          >
            {label}
          </button>
        ))}
      </div>

      {loading ? (
        <SkeletonCards count={4} label="Loading communities" />
      ) : visible.length === 0 ? (
        <section className="poko-card" style={{ borderRadius: 8, padding: '3rem 1.5rem', textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.45rem' }}>
          <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
            {tab === 'joined' ? 'Not in any communities yet' : 'No communities yet'}
          </h2>
          <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            {authenticated
              ? 'Create a community to group players and creators.'
              : 'Sign in to create or join communities.'}
          </p>
          {!authenticated && (
            <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34, marginTop: 6 }}>
              Sign In
            </Link>
          )}
        </section>
      ) : (
        <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(220px, 1fr))', gap: '0.85rem' }}>
          {visible.map((c) => (
            <div
              key={c.id}
              style={{
                borderRadius: 8,
                background: 'var(--poko-surface)',
                border: '1px solid var(--poko-border-muted)',
                padding: '1rem',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.55rem',
              }}
            >
              <Link
                href={`/communities/${encodeURIComponent(c.id)}`}
                style={{ display: 'flex', alignItems: 'center', gap: '0.7rem', textDecoration: 'none', color: 'inherit' }}
              >
                <span
                  aria-hidden="true"
                  style={{
                    width: 44,
                    height: 44,
                    borderRadius: 8,
                    background: 'var(--poko-btn-secondary)',
                    display: 'inline-flex',
                    alignItems: 'center',
                    justifyContent: 'center',
                    fontWeight: 800,
                    fontSize: '0.9rem',
                    overflow: 'hidden',
                    flexShrink: 0,
                  }}
                >
                  {c.iconUrl || localIcons[c.id] ? (
                    <img
                      src={c.iconUrl ?? localIcons[c.id]}
                      alt=""
                      style={{ width: '100%', height: '100%', objectFit: 'cover', display: 'block' }}
                    />
                  ) : (
                    c.name.slice(0, 2).toUpperCase()
                  )}
                </span>
                <div style={{ minWidth: 0 }}>
                  <div style={{ fontWeight: 700, fontSize: '0.9rem', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                    {c.name}
                  </div>
                  <div style={{ fontSize: '0.74rem', color: 'var(--poko-text-muted)' }}>
                    {c.members} {c.members === 1 ? 'member' : 'members'}
                  </div>
                </div>
              </Link>
              {c.description && (
                <div style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', lineHeight: 1.4 }}>
                  {c.description}
                </div>
              )}
              {authenticated && (
                c.joined ? (
                  <button
                    type="button"
                    onClick={() => handleMembership(c.id, true)}
                    className="poko-btn poko-btn-ghost"
                    style={{ height: 30, fontSize: '0.76rem', marginTop: 'auto' }}
                  >
                    Leave
                  </button>
                ) : c.isPrivate ? (
                  <Link
                    href={`/communities/${encodeURIComponent(c.id)}`}
                    className="poko-btn poko-btn-ghost"
                    style={{ height: 30, fontSize: '0.76rem', marginTop: 'auto' }}
                  >
                    Invite Only
                  </Link>
                ) : (
                  <button
                    type="button"
                    onClick={() => handleMembership(c.id, false)}
                    className="poko-btn poko-btn-blue"
                    style={{ height: 30, fontSize: '0.76rem', marginTop: 'auto' }}
                  >
                    Join
                  </button>
                )
              )}
            </div>
          ))}
        </div>
      )}
    </main>
  );
}
