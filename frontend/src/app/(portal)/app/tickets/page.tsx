'use client';

import Link from 'next/link';
import { useEffect, useRef, useState } from 'react';
import { SkeletonRows } from '@/components/ui/Skeleton';
import type { SupportTicket } from '@/app/api/player/tickets/route';

const CATEGORIES = [
  { value: 'account', label: 'Account & Sign-in' },
  { value: 'safety', label: 'Safety & Moderation' },
  { value: 'bug', label: 'Bug Report' },
  { value: 'publishing', label: 'Studio & Publishing' },
  { value: 'billing', label: 'Pokoins & Billing' },
] as const;

const PRIORITIES = [
  { value: 'low', label: 'Low' },
  { value: 'normal', label: 'Normal' },
  { value: 'high', label: 'High' },
  { value: 'urgent', label: 'Urgent' },
] as const;

const PLATFORMS = [
  { value: 'web', label: 'Web Browser' },
  { value: 'windows', label: 'Windows Client' },
  { value: 'macos', label: 'macOS Client' },
  { value: 'linux', label: 'Linux Client' },
  { value: 'studio', label: 'PokoX Studio' },
] as const;

const MAX_SCREENSHOT_BYTES = 500 * 1024;
const ALLOWED_MIME = new Set(['image/png', 'image/jpeg', 'image/webp']);
const EMAIL_RE = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;

function priorityStyle(priority?: string): { bg: string; color: string } {
  switch (priority) {
    case 'urgent':
      return { bg: 'rgba(229, 57, 53, 0.16)', color: 'var(--poko-danger)' };
    case 'high':
      return { bg: 'rgba(245, 158, 11, 0.16)', color: '#f59e0b' };
    case 'low':
      return { bg: 'var(--poko-surface-elevated)', color: 'var(--poko-text-muted)' };
    default:
      return { bg: 'rgba(51, 95, 255, 0.16)', color: 'var(--poko-blue)' };
  }
}

export default function SupportTicketsPage() {
  const [authenticated, setAuthenticated] = useState(false);
  const [tickets, setTickets] = useState<SupportTicket[]>([]);
  const [subject, setSubject] = useState('');
  const [contactEmail, setContactEmail] = useState('');
  const [category, setCategory] = useState<string>('bug');
  const [priority, setPriority] = useState<string>('normal');
  const [platform, setPlatform] = useState<string>('web');
  const [referenceUrl, setReferenceUrl] = useState('');
  const [message, setMessage] = useState('');
  const [screenshotDataUrl, setScreenshotDataUrl] = useState<string | null>(null);
  const [screenshotName, setScreenshotName] = useState<string | null>(null);
  const [expandedId, setExpandedId] = useState<string | null>(null);
  const [lightboxSrc, setLightboxSrc] = useState<string | null>(null);
  const [filterText, setFilterText] = useState('');
  const [filterCategory, setFilterCategory] = useState<string>('all');
  const [copiedId, setCopiedId] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const [submitting, setSubmitting] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const fileInputRef = useRef<HTMLInputElement | null>(null);

  useEffect(() => {
    fetch('/api/player/tickets', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; tickets: SupportTicket[] }>)
      .then((data) => {
        setAuthenticated(Boolean(data.authenticated));
        setTickets(Array.isArray(data.tickets) ? data.tickets : []);
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    if (!lightboxSrc) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setLightboxSrc(null);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [lightboxSrc]);

  function handleScreenshotChange(e: React.ChangeEvent<HTMLInputElement>) {
    setError(null);
    const file = e.target.files?.[0];
    if (!file) return;
    if (!ALLOWED_MIME.has(file.type)) {
      setError('Screenshot must be a PNG, JPG, or WebP image.');
      e.target.value = '';
      return;
    }
    if (file.size > MAX_SCREENSHOT_BYTES) {
      setError('Screenshot must be 500 KB or smaller.');
      e.target.value = '';
      return;
    }
    const reader = new FileReader();
    reader.onload = () => {
      if (typeof reader.result === 'string') {
        setScreenshotDataUrl(reader.result);
        setScreenshotName(file.name);
      }
    };
    reader.onerror = () => {
      setError('Could not read the selected image.');
    };
    reader.readAsDataURL(file);
  }

  function clearScreenshot() {
    setScreenshotDataUrl(null);
    setScreenshotName(null);
    if (fileInputRef.current) fileInputRef.current.value = '';
  }

  async function handleCopyId(id: string) {
    try {
      await navigator.clipboard.writeText(id);
      setCopiedId(id);
      window.setTimeout(() => setCopiedId((prev) => (prev === id ? null : prev)), 1500);
    } catch {
      // ignore clipboard errors
    }
  }

  async function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    setError(null);
    setNotice(null);

    const trimmedEmail = contactEmail.trim();
    const trimmedRef = referenceUrl.trim();
    if (!EMAIL_RE.test(trimmedEmail)) {
      setError('Please enter a valid email address so we can reply to you.');
      return;
    }
    if (trimmedRef && !/^https?:\/\//i.test(trimmedRef)) {
      setError('Reference link must start with http:// or https://.');
      return;
    }

    setSubmitting(true);
    try {
      const res = await fetch('/api/player/tickets', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          subject: subject.trim(),
          contactEmail: trimmedEmail,
          category,
          priority,
          platform,
          referenceUrl: trimmedRef || undefined,
          message: message.trim(),
          screenshotDataUrl: screenshotDataUrl || undefined,
        }),
      });
      const data = (await res.json()) as {
        error?: string;
        ticket?: SupportTicket;
        tickets?: SupportTicket[];
      };
      if (!res.ok) {
        setError(data.error ?? 'Could not submit ticket.');
        return;
      }
      setSubject('');
      setReferenceUrl('');
      setMessage('');
      setPriority('normal');
      clearScreenshot();
      if (Array.isArray(data.tickets)) setTickets(data.tickets);
      if (data.ticket) {
        setExpandedId(data.ticket.id);
        setNotice(`Ticket ${data.ticket.id} submitted. We'll reply to ${trimmedEmail}.`);
      } else {
        setNotice('Ticket submitted.');
      }
    } catch {
      setError('Network error while submitting ticket.');
    } finally {
      setSubmitting(false);
    }
  }

  const visibleTickets = tickets.filter((t) => {
    if (filterCategory !== 'all' && t.category !== filterCategory) return false;
    const q = filterText.trim().toLowerCase();
    if (!q) return true;
    return (
      t.subject.toLowerCase().includes(q) ||
      t.id.toLowerCase().includes(q) ||
      t.message.toLowerCase().includes(q)
    );
  });

  const fieldLabelStyle = {
    display: 'block',
    fontSize: '0.75rem',
    fontWeight: 600,
    color: 'var(--poko-text-muted)',
    marginBottom: '0.35rem',
  } as const;

  return (
    <main
      className="poko-page-narrow"
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: '1.5rem',
        paddingBottom: '5.5rem',
        minWidth: 0,
      }}
    >
      <div className="poko-page-header" style={{ marginBottom: 0, flexWrap: 'wrap', gap: '0.75rem' }}>
        <h1 className="poko-page-title">Support</h1>
        <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap' }}>
          <Link href="/docs" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
            Docs
          </Link>
          <Link href="/status" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
            Status
          </Link>
        </div>
      </div>

      {loading ? (
        <SkeletonRows rows={3} label="Loading tickets" />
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
          <div style={{ minWidth: 0 }}>
            <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Sign in to contact support</div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
              Submit a ticket with details and screenshots, and track updates from your account.
            </div>
          </div>
          <Link href="/login" className="poko-btn poko-btn-blue">
            Sign In
          </Link>
        </section>
      ) : (
        <>
          <section
            style={{
              borderRadius: 8,
              background: 'var(--poko-surface)',
              padding: '1.25rem 1.4rem',
              minWidth: 0,
            }}
          >
            <h2 style={{ margin: '0 0 1rem', fontSize: '1.05rem', fontWeight: 700 }}>
              Submit a Request
            </h2>
            <form onSubmit={handleSubmit} style={{ display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(220px, 1fr))', gap: '0.75rem' }}>
                <div style={{ minWidth: 0 }}>
                  <label htmlFor="ticket-subject" style={fieldLabelStyle}>
                    Subject *
                  </label>
                  <input
                    id="ticket-subject"
                    type="text"
                    required
                    minLength={3}
                    maxLength={100}
                    className="poko-input"
                    value={subject}
                    onChange={(e) => setSubject(e.target.value)}
                    placeholder="Short summary of the issue"
                    style={{ width: '100%' }}
                  />
                </div>
                <div style={{ minWidth: 0 }}>
                  <label htmlFor="ticket-email" style={fieldLabelStyle}>
                    Contact Email *
                  </label>
                  <input
                    id="ticket-email"
                    type="email"
                    required
                    maxLength={254}
                    className="poko-input"
                    value={contactEmail}
                    onChange={(e) => setContactEmail(e.target.value)}
                    placeholder="you@example.com"
                    autoComplete="email"
                    style={{ width: '100%' }}
                  />
                </div>
              </div>

              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(170px, 1fr))', gap: '0.75rem' }}>
                <div style={{ minWidth: 0 }}>
                  <label htmlFor="ticket-category" style={fieldLabelStyle}>
                    Category
                  </label>
                  <select
                    id="ticket-category"
                    className="poko-select"
                    value={category}
                    onChange={(e) => setCategory(e.target.value)}
                    style={{ width: '100%', height: 38 }}
                  >
                    {CATEGORIES.map((c) => (
                      <option key={c.value} value={c.value}>
                        {c.label}
                      </option>
                    ))}
                  </select>
                </div>
                <div style={{ minWidth: 0 }}>
                  <label htmlFor="ticket-priority" style={fieldLabelStyle}>
                    Priority
                  </label>
                  <select
                    id="ticket-priority"
                    className="poko-select"
                    value={priority}
                    onChange={(e) => setPriority(e.target.value)}
                    style={{ width: '100%', height: 38 }}
                  >
                    {PRIORITIES.map((p) => (
                      <option key={p.value} value={p.value}>
                        {p.label}
                      </option>
                    ))}
                  </select>
                </div>
                <div style={{ minWidth: 0 }}>
                  <label htmlFor="ticket-platform" style={fieldLabelStyle}>
                    Platform
                  </label>
                  <select
                    id="ticket-platform"
                    className="poko-select"
                    value={platform}
                    onChange={(e) => setPlatform(e.target.value)}
                    style={{ width: '100%', height: 38 }}
                  >
                    {PLATFORMS.map((p) => (
                      <option key={p.value} value={p.value}>
                        {p.label}
                      </option>
                    ))}
                  </select>
                </div>
              </div>

              <div style={{ minWidth: 0 }}>
                <label htmlFor="ticket-ref-url" style={fieldLabelStyle}>
                  Experience or Page Link (optional)
                </label>
                <input
                  id="ticket-ref-url"
                  type="url"
                  maxLength={300}
                  className="poko-input"
                  value={referenceUrl}
                  onChange={(e) => setReferenceUrl(e.target.value)}
                  placeholder="https://..."
                  style={{ width: '100%' }}
                />
              </div>

              <div style={{ minWidth: 0 }}>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'baseline', gap: '0.5rem' }}>
                  <label htmlFor="ticket-message" style={fieldLabelStyle}>
                    Description *
                  </label>
                  <span style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)' }}>
                    {message.length}/2000
                  </span>
                </div>
                <textarea
                  id="ticket-message"
                  required
                  minLength={10}
                  maxLength={2000}
                  rows={5}
                  className="poko-input"
                  value={message}
                  onChange={(e) => setMessage(e.target.value)}
                  placeholder="What happened, and what steps can we take to reproduce it?"
                  style={{
                    width: '100%',
                    minHeight: 110,
                    fontSize: '0.84rem',
                    padding: '0.65rem 0.75rem',
                    resize: 'vertical',
                    boxSizing: 'border-box',
                  }}
                />
              </div>

              <div style={{ minWidth: 0 }}>
                <label style={fieldLabelStyle}>
                  Screenshot Attachment (optional · PNG, JPG, WebP · max 500 KB)
                </label>
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flexWrap: 'wrap' }}>
                  <input
                    ref={fileInputRef}
                    id="ticket-screenshot"
                    type="file"
                    accept="image/png,image/jpeg,image/webp"
                    onChange={handleScreenshotChange}
                    style={{ display: 'none' }}
                  />
                  <button
                    type="button"
                    onClick={() => fileInputRef.current?.click()}
                    className="poko-btn poko-btn-ghost"
                    style={{ height: 34 }}
                  >
                    {screenshotDataUrl ? 'Replace Screenshot' : 'Attach Screenshot'}
                  </button>
                  {screenshotDataUrl && (
                    <div
                      style={{
                        display: 'inline-flex',
                        alignItems: 'center',
                        gap: '0.6rem',
                        padding: '0.35rem 0.55rem',
                        borderRadius: 8,
                        background: 'var(--poko-surface-elevated)',
                        maxWidth: '100%',
                        minWidth: 0,
                      }}
                    >
                      <img
                        src={screenshotDataUrl}
                        alt="Screenshot preview"
                        onClick={() => setLightboxSrc(screenshotDataUrl)}
                        style={{
                          width: 44,
                          height: 44,
                          objectFit: 'cover',
                          borderRadius: 6,
                          cursor: 'pointer',
                          flexShrink: 0,
                        }}
                      />
                      <span
                        style={{
                          fontSize: '0.78rem',
                          color: 'var(--poko-text-muted)',
                          overflow: 'hidden',
                          textOverflow: 'ellipsis',
                          whiteSpace: 'nowrap',
                          maxWidth: 200,
                        }}
                      >
                        {screenshotName ?? 'screenshot.png'}
                      </span>
                      <button
                        type="button"
                        onClick={clearScreenshot}
                        className="poko-icon-btn"
                        aria-label="Remove screenshot"
                      >
                        ×
                      </button>
                    </div>
                  )}
                </div>
              </div>

              <div
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  justifyContent: 'space-between',
                  flexWrap: 'wrap',
                  gap: '0.65rem',
                  paddingTop: '0.25rem',
                }}
              >
                <div
                  role={error ? 'alert' : notice ? 'status' : undefined}
                  style={{
                    fontSize: '0.8rem',
                    color: error ? 'var(--poko-danger)' : 'var(--poko-green)',
                    minWidth: 0,
                    overflowWrap: 'anywhere',
                  }}
                >
                  {error ?? notice ?? ''}
                </div>
                <button type="submit" disabled={submitting} className="poko-btn poko-btn-blue">
                  {submitting ? 'Submitting...' : 'Submit Ticket'}
                </button>
              </div>
            </form>
          </section>

          <section aria-label="Your tickets" style={{ minWidth: 0 }}>
            <div
              className="poko-section-head"
              style={{ flexWrap: 'wrap', gap: '0.75rem', alignItems: 'center' }}
            >
              <h2 style={{ margin: 0 }}>Your Tickets ({tickets.length})</h2>
              {tickets.length > 0 && (
                <div style={{ display: 'flex', flexWrap: 'wrap', gap: '0.5rem', alignItems: 'center' }}>
                  <input
                    type="search"
                    value={filterText}
                    onChange={(e) => setFilterText(e.target.value)}
                    placeholder="Search tickets..."
                    aria-label="Search tickets"
                    className="poko-input"
                    style={{ height: 34, width: 180, fontSize: '0.8rem' }}
                  />
                  <select
                    value={filterCategory}
                    onChange={(e) => setFilterCategory(e.target.value)}
                    aria-label="Filter by category"
                    className="poko-select"
                    style={{ height: 34, fontSize: '0.8rem' }}
                  >
                    <option value="all">All categories</option>
                    {CATEGORIES.map((c) => (
                      <option key={c.value} value={c.value}>
                        {c.label}
                      </option>
                    ))}
                  </select>
                </div>
              )}
            </div>

            <div
              style={{
                borderRadius: 8,
                background: 'var(--poko-surface)',
                overflow: 'hidden',
              }}
            >
              {visibleTickets.length === 0 ? (
                <div className="settings-row">
                  <div className="settings-row-value">
                    {tickets.length === 0 ? 'No tickets submitted yet.' : 'No tickets match your filter.'}
                  </div>
                </div>
              ) : (
                visibleTickets.map((t) => {
                  const expanded = expandedId === t.id;
                  const pStyle = priorityStyle(t.priority);
                  return (
                    <div
                      key={t.id}
                      style={{
                        borderBottom: '1px solid var(--poko-border-muted)',
                      }}
                    >
                      <button
                        type="button"
                        onClick={() => setExpandedId((prev) => (prev === t.id ? null : t.id))}
                        style={{
                          width: '100%',
                          padding: '0.9rem 1.15rem',
                          border: 0,
                          background: 'transparent',
                          color: 'var(--poko-text)',
                          display: 'flex',
                          alignItems: 'center',
                          justifyContent: 'space-between',
                          gap: '0.75rem',
                          textAlign: 'left',
                          cursor: 'pointer',
                          flexWrap: 'wrap',
                        }}
                      >
                        <div style={{ minWidth: 0, flex: '1 1 200px' }}>
                          <div
                            style={{
                              fontWeight: 700,
                              fontSize: '0.9rem',
                              overflowWrap: 'anywhere',
                            }}
                          >
                            {t.subject}
                          </div>
                          <div
                            style={{
                              fontSize: '0.75rem',
                              color: 'var(--poko-text-dim)',
                              marginTop: 2,
                              overflowWrap: 'anywhere',
                            }}
                          >
                            {t.id} · {t.category} · {t.platform ?? 'web'} · {new Date(t.createdAt).toLocaleDateString()}
                            {t.screenshotDataUrl ? ' · Screenshot attached' : ''}
                          </div>
                        </div>
                        <div style={{ display: 'flex', alignItems: 'center', gap: '0.45rem', flexShrink: 0 }}>
                          <span
                            style={{
                              fontSize: '0.7rem',
                              fontWeight: 600,
                              padding: '0.18rem 0.5rem',
                              borderRadius: 999,
                              background: pStyle.bg,
                              color: pStyle.color,
                              textTransform: 'capitalize',
                            }}
                          >
                            {t.priority ?? 'normal'}
                          </span>
                          <span
                            style={{
                              fontSize: '0.7rem',
                              fontWeight: 600,
                              padding: '0.18rem 0.5rem',
                              borderRadius: 999,
                              background: 'rgba(16, 185, 129, 0.14)',
                              color: 'var(--poko-green)',
                              textTransform: 'capitalize',
                            }}
                          >
                            {t.status}
                          </span>
                        </div>
                      </button>

                      {expanded && (
                        <div
                          style={{
                            padding: '0 1.15rem 1.1rem',
                            display: 'flex',
                            flexDirection: 'column',
                            gap: '0.75rem',
                            fontSize: '0.84rem',
                          }}
                        >
                          <div
                            style={{
                              padding: '0.75rem 0.9rem',
                              borderRadius: 8,
                              background: 'var(--poko-surface-elevated)',
                              whiteSpace: 'pre-wrap',
                              overflowWrap: 'anywhere',
                              lineHeight: 1.5,
                            }}
                          >
                            {t.message}
                          </div>

                          <div
                            style={{
                              display: 'flex',
                              flexWrap: 'wrap',
                              gap: '0.85rem',
                              fontSize: '0.78rem',
                              color: 'var(--poko-text-muted)',
                              alignItems: 'center',
                            }}
                          >
                            {t.contactEmail && (
                              <span style={{ overflowWrap: 'anywhere' }}>
                                Contact: <strong style={{ color: 'var(--poko-text)' }}>{t.contactEmail}</strong>
                              </span>
                            )}
                            {t.referenceUrl && (
                              <a
                                href={t.referenceUrl}
                                target="_blank"
                                rel="noopener noreferrer"
                                style={{ color: 'var(--poko-blue)', overflowWrap: 'anywhere' }}
                              >
                                {t.referenceUrl}
                              </a>
                            )}
                            <button
                              type="button"
                              onClick={() => handleCopyId(t.id)}
                              className="poko-btn poko-btn-ghost"
                              style={{ height: 26, fontSize: '0.72rem', padding: '0 0.6rem' }}
                            >
                              {copiedId === t.id ? 'Copied ID' : 'Copy Ticket ID'}
                            </button>
                          </div>

                          {t.screenshotDataUrl && (
                            <div>
                              <img
                                src={t.screenshotDataUrl}
                                alt={`Attachment for ${t.id}`}
                                onClick={() => setLightboxSrc(t.screenshotDataUrl ?? null)}
                                style={{
                                  maxWidth: '100%',
                                  maxHeight: 240,
                                  borderRadius: 8,
                                  border: '1px solid var(--poko-border-muted)',
                                  cursor: 'zoom-in',
                                  display: 'block',
                                }}
                              />
                            </div>
                          )}
                        </div>
                      )}
                    </div>
                  );
                })
              )}
            </div>
          </section>
        </>
      )}

      {lightboxSrc && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Screenshot preview"
          onClick={() => setLightboxSrc(null)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1300,
            background: 'rgba(0, 0, 0, 0.82)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1.5rem',
          }}
        >
          <img
            src={lightboxSrc}
            alt="Full screenshot preview"
            onClick={(e) => e.stopPropagation()}
            style={{
              maxWidth: '92vw',
              maxHeight: '88vh',
              borderRadius: 8,
              boxShadow: '0 12px 40px rgba(0, 0, 0, 0.6)',
            }}
          />
          <button
            type="button"
            aria-label="Close preview"
            onClick={() => setLightboxSrc(null)}
            className="poko-btn poko-btn-ghost"
            style={{ position: 'fixed', top: 18, right: 18, height: 36 }}
          >
            Close
          </button>
        </div>
      )}
    </main>
  );
}
