'use client';

import Link from 'next/link';
import { useState } from 'react';
import { Icon } from '@/components/ui/Icon';
import { buildPokoPlayUri } from '@/lib/launcher/protocol';
import { recordRecentGame } from '@/lib/chat';

export function PlayLauncherButton({ word, valid }: { word: string; valid: boolean }) {
  const [launched, setLaunched] = useState(false);

  function handlePlay() {
    if (!valid) return;
    recordRecentGame(word);
    setLaunched(true);
    window.location.href = buildPokoPlayUri(word);
  }

  return (
    <div className="poko-play-wrap">
      <button type="button" onClick={handlePlay} disabled={!valid} className="poko-btn poko-btn-green">
        <Icon name="play" width="15" height="15" /> Play in PokoX
      </button>

      {!valid && (
        <span className="play-error" role="status">
          Words must be 3–24 characters.
        </span>
      )}

      {launched && (
        <div className="launch-note" role="status">
          Launching <code>pokox://play/{word}</code>… Didn&apos;t open?{' '}
          <Link href="/download">Download PokoX</Link> or run <code>pokox.exe</code> once.
        </div>
      )}
    </div>
  );
}
