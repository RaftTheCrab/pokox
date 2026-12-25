'use client';

import { useEffect, useState } from 'react';
import Link from 'next/link';
import { useSession } from '@/components/auth/SessionProvider';

interface ReportButtonProps {
  word: string;
  title: string;
}

/**
 * Wires the OD-4 D4 portal report endpoint (POST /api/games/[word]/report)
 * with kind: "scene". The backend resolves the published manifest CID and
 * writes one append-only case row.
 */
const REPORT_REASONS = [
  'Inappropriate Content',
  'Harassment or Abuse',
  'Exploiting or Cheating',
  'Scam or Spam',
  'Other',
] as const;

export function ReportButton({ word, title }: ReportButtonProps) {
  const { authenticated } = useSession();
  const [open, setOpen] = useState(false);
  const [reason, setReason] = useState<string>(REPORT_REASONS[0]);
  const [note, setNote] = useState('');
  const [submitting, setSubmitting] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [result, setResult] = useState<{ caseId?: string; deduped?: boolean } | null>(null);

  useEffect(() => {
    if (!open) return;
    function onKeyDown(e: KeyboardEvent) {
      if (e.key === 'Escape') setOpen(false);
    }
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [open]);

  function openModal() {
    setError(null);
    setResult(null);
    setNote('');
    setOpen(true);
  }

  async function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    if (submitting) return;
    setSubmitting(true);
    setError(null);
    try {
      const res = await fetch(`/api/games/${encodeURIComponent(word)}/report`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          kind: 'scene',
          note: note.trim() ? `[${reason}] ${note.trim()}` : `[${reason}]`,
        }),
      });
      const data = (await res.json()) as {
        reported?: boolean;
        case_id?: string;
        deduped?: boolean;
        error?: string;
      };
      if (!res.ok) {
        setError(data.error ?? 'Could not submit report.');
        return;
      }
      setResult({ caseId: data.case_id, deduped: data.deduped });
    } catch {
      setError('Network error. Please try again.');
    } finally {
      setSubmitting(false);
    }
  }

  return (
    <>
      <button
        type="button"
        className="poko-btn poko-btn-ghost"
        onClick={openModal}
        title={`Report ${title}`}
        style={{ height: 38, padding: '0 0.9rem', borderRadius: 8, gap: '0.45rem', cursor: 'pointer' }}
      >
        <svg
          width={15}
          height={15}
          viewBox="0 0 24 24"
          fill="none"
          stroke="currentColor"
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
          aria-hidden="true"
        >
          <path d="M4 15s1-1 4-1 5 2 8 2 4-1 4-1V3s-1 1-4 1-5-2-8-2-4 1-4 1z" />
          <line x1="4" x2="4" y1="22" y2="15" />
        </svg>
        <span>Report</span>
      </button>

      {open && (
        <div
          role="dialog"
          aria-modal="true"
          aria-labelledby="report-experience-title"
          onClick={(e) => {
            if (e.target === e.currentTarget) setOpen(false);
          }}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1200,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
            background: 'rgba(0, 0, 0, 0.65)',
            backdropFilter: 'blur(4px)',
          }}
        >
          <div
            className="poko-card"
            style={{
              width: '100%',
              maxWidth: 420,
              borderRadius: 12,
              padding: '1.25rem',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.85rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: '0.75rem' }}>
              <h2 id="report-experience-title" style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
                Report {title}
              </h2>
              <button
                type="button"
                aria-label="Close report dialog"
                onClick={() => setOpen(false)}
                className="poko-btn poko-btn-ghost"
                style={{ width: 32, height: 32, padding: 0, borderRadius: 8, cursor: 'pointer' }}
              >
                ×
              </button>
            </div>

            {!authenticated ? (
              <div style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
                <p style={{ margin: 0, fontSize: '0.86rem', color: 'var(--poko-text-muted)' }}>
                  Please sign in to submit a report for moderation review.
                </p>
                <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem' }}>
                  <button
                    type="button"
                    className="poko-btn poko-btn-ghost"
                    onClick={() => setOpen(false)}
                    style={{ height: 36, cursor: 'pointer' }}
                  >
                    Cancel
                  </button>
                  <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 36 }}>
                    Sign In
                  </Link>
                </div>
              </div>
            ) : result ? (
              <div style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
                <p style={{ margin: 0, fontSize: '0.88rem', color: 'var(--poko-text)' }}>
                  {result.deduped
                    ? 'You already have an open report for this experience.'
                    : 'Report submitted for moderation review.'}
                </p>
                {result.caseId && (
                  <p style={{ margin: 0, fontSize: '0.78rem', color: 'var(--poko-text-muted)' }}>
                    Case ID: <code>{result.caseId}</code>
                  </p>
                )}
                <div style={{ display: 'flex', justifyContent: 'flex-end' }}>
                  <button
                    type="button"
                    className="poko-btn poko-btn-blue"
                    onClick={() => setOpen(false)}
                    style={{ height: 36, cursor: 'pointer' }}
                  >
                    Done
                  </button>
                </div>
              </div>
            ) : (
              <form onSubmit={handleSubmit} style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
                <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                  Tell us what&apos;s wrong with this experience so our moderation team can review it.
                </p>
                <label htmlFor="report-reason" style={{ fontSize: '0.82rem', fontWeight: 600 }}>
                  Reason
                </label>
                <select
                  id="report-reason"
                  value={reason}
                  onChange={(e) => setReason(e.target.value)}
                  className="poko-select"
                  style={{ width: '100%' }}
                >
                  {REPORT_REASONS.map((r) => (
                    <option key={r} value={r}>
                      {r}
                    </option>
                  ))}
                </select>
                <label htmlFor="report-note" style={{ fontSize: '0.82rem', fontWeight: 600 }}>
                  Details (optional)
                </label>
                <textarea
                  id="report-note"
                  name="note"
                  value={note}
                  onChange={(e) => setNote(e.target.value)}
                  maxLength={500}
                  rows={4}
                  placeholder="Share context for reviewers..."
                  className="poko-input"
                  style={{ width: '100%', resize: 'vertical', padding: '0.6rem 0.75rem' }}
                />
                {error && (
                  <p role="alert" style={{ margin: 0, fontSize: '0.82rem', color: 'var(--poko-danger)' }}>
                    {error}
                  </p>
                )}
                <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem', marginTop: '0.2rem' }}>
                  <button
                    type="button"
                    className="poko-btn poko-btn-ghost"
                    onClick={() => setOpen(false)}
                    disabled={submitting}
                    style={{ height: 36, cursor: 'pointer' }}
                  >
                    Cancel
                  </button>
                  <button
                    type="submit"
                    className="poko-btn poko-btn-blue"
                    disabled={submitting}
                    style={{ height: 36, cursor: 'pointer' }}
                  >
                    {submitting ? 'Submitting…' : 'Submit Report'}
                  </button>
                </div>
              </form>
            )}
          </div>
        </div>
      )}
    </>
  );
}
