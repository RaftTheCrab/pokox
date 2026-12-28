'use client';

// OD-1 D1 — the like-% badge. Renders only when a real vote aggregate exists
// (a game with zero votes shows nothing — never a fabricated percentage).
// Clicking casts a like via POST /api/games/[word]/feedback; the server's
// flip-on-double-vote rule means a second click toggles the vote off. Signed-out
// visitors get a 401 and the badge simply stays read-only — no error UI on a
// decorative signal. Card badges sit inside the card's <Link>, so the click
// must preventDefault to vote without navigating.
//
// Styling migrated to Tailwind utilities (OD-1 PR1); the dark-scrim overlay
// colors are theme-invariant and come from the --poko-badge-* tokens. The
// `like-badge` class stays: tests assert it and the game-detail CSS overrides
// it in the detail-actions context.
import { useState } from 'react';

export function LikeBadge({ word, likePct }: { word: string; likePct?: number | null }) {
  // Local copy of the aggregate; updated from the server's post-vote response.
  const [pct, setPct] = useState<number | null | undefined>(likePct);
  const [pending, setPending] = useState(false);

  if (pct === null || pct === undefined) return null;

  async function vote(event: React.MouseEvent<HTMLButtonElement>) {
    event.preventDefault();
    event.stopPropagation();
    if (pending) return;
    setPending(true);
    try {
      const res = await fetch(`/api/games/${encodeURIComponent(word)}/feedback`, {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ value: 1 }),
      });
      if (res.ok) {
        const state = (await res.json()) as { voted: number | null; likePct: number | null };
        setPct(state.likePct);
      }
      // 401 (signed out) and 429 (rate limited) leave the badge as it was.
    } catch {
      // Network failure: the badge keeps its last honest value.
    } finally {
      setPending(false);
    }
  }

  return (
    <button
      type="button"
      className={`like-badge inline-flex h-[26px] cursor-pointer items-center gap-[0.3rem] rounded-full border border-[var(--poko-badge-border)] bg-[var(--poko-badge-bg)] px-[0.55rem] text-[0.74rem] font-bold leading-none tabular-nums text-[var(--poko-badge-text)] backdrop-blur-[6px] transition-[border-color,background-color] duration-[140ms] ease-[ease] hover:border-[var(--poko-badge-border-hover)] hover:bg-[var(--poko-badge-bg-hover)]${
        pending ? ' opacity-60 cursor-progress' : ''
      }`}
      onClick={vote}
      title="Vote for this game"
      aria-label={`${pct}% of players like this game`}
    >
      <svg
        className="text-positive"
        width="12"
        height="12"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
        aria-hidden="true"
      >
        <path d="M14 9V5a3 3 0 0 0-3-3l-4 9v11h11.28a2 2 0 0 0 2-1.7l1.38-9a2 2 0 0 0-2-2.3zM7 22H4a2 2 0 0 1-2-2v-7a2 2 0 0 1 2-2h3" />
      </svg>
      {pct}%
    </button>
  );
}
