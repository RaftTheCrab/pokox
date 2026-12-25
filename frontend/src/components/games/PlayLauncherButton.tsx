'use client';

import Link from 'next/link';
import { useState } from 'react';
import { requestLaunchHandle } from '@/lib/games/launch-flow';
import { recordRecentGame } from '@/lib/chat';

/**
 * OD-3 D3-portal: a signed-in click requests a launch handle from
 * /api/play/ticket and only then navigates to the pokox:// deep link —
 * which carries the handle, never a ticket or secret.
 */
export function PlayLauncherButton({ word, valid }: { word: string; valid: boolean }) {
  const [pending, setPending] = useState(false);
  const [deepLink, setDeepLink] = useState<string | null>(null);
  const [signedOut, setSignedOut] = useState(false);
  const [error, setError] = useState<string | null>(null);

  async function handlePlay() {
    if (!valid || pending) return;
    setPending(true);
    setSignedOut(false);
    setError(null);
    const outcome = await requestLaunchHandle(word);
    setPending(false);
    if (outcome.kind === 'launched') {
      recordRecentGame(word);
      setDeepLink(outcome.deepLink);
      window.location.href = outcome.deepLink;
      return;
    }
    if (outcome.kind === 'signed-out') {
      setSignedOut(true);
      return;
    }
    setError(outcome.message);
  }

  return (
    <div className="poko-play-wrap">
      <button
        type="button"
        onClick={handlePlay}
        disabled={!valid || pending}
        aria-busy={pending}
        aria-label={pending ? 'Preparing launch' : 'Play'}
        title={pending ? 'Preparing launch…' : 'Play'}
        className="poko-play-btn"
      >
        {pending ? (
          <span className="poko-play-spinner" aria-hidden="true" />
        ) : (
          <svg
            width={24}
            height={24}
            viewBox="0 0 24 24"
            fill="currentColor"
            aria-hidden="true"
            style={{ marginLeft: 2 }}
          >
            <path d="M6.5 4.8a1 1 0 0 1 1.52-.85l11.6 7.2a1 1 0 0 1 0 1.7l-11.6 7.2A1 1 0 0 1 6.5 19.2V4.8Z" />
          </svg>
        )}
      </button>

      {!valid && (
        <span className="play-error" role="status">
          Words must be 3–24 characters.
        </span>
      )}

      {signedOut && (
        <span className="play-error" role="status">
          Please <Link href="/login">sign in</Link> before playing.
        </span>
      )}

      {error && (
        <span className="play-error" role="status">
          {error}
        </span>
      )}

      {deepLink && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Launching PokoX"
          onClick={() => setDeepLink(null)}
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
            className="poko-card poko-animate-in"
            onClick={(e) => e.stopPropagation()}
            style={{
              width: '100%',
              maxWidth: 380,
              padding: '1.75rem 1.5rem',
              borderRadius: 'var(--poko-radius-lg)',
              display: 'flex',
              flexDirection: 'column',
              alignItems: 'center',
              textAlign: 'center',
              gap: '0.85rem',
            }}
          >
            <img src="/images/branding/pokox-logo.svg" alt="" width={40} height={40} style={{ display: 'block' }} />
            <h2 style={{ margin: 0, fontSize: '1.15rem', fontWeight: 700 }}>
              PokoX is now loading
            </h2>
            <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)', lineHeight: 1.5 }}>
              If the app doesn&apos;t open automatically, download and install PokoX below.
            </p>
            <div style={{ display: 'flex', flexDirection: 'column', gap: '0.5rem', width: '100%', marginTop: '0.25rem' }}>
              <Link href="/download" className="poko-btn poko-btn-blue" style={{ width: '100%', height: 38 }}>
                Download PokoX
              </Link>
              <button
                type="button"
                onClick={() => setDeepLink(null)}
                className="poko-btn poko-btn-ghost"
                style={{ width: '100%', height: 34 }}
              >
                Close
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
