'use client';

import Link from 'next/link';
import { useState } from 'react';
import { Icon } from '@/components/ui/Icon';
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
        className="poko-btn poko-btn-green"
      >
        <Icon name="play" width="15" height="15" />
        {pending ? 'Preparing launch…' : 'Play in PokoX'}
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
        <div className="launch-note" role="status">
          Launching <code>{deepLink}</code>… Didn&apos;t open?{' '}
          <Link href="/download">Download PokoX</Link> or run <code>pokox.exe</code> once.
        </div>
      )}
    </div>
  );
}
