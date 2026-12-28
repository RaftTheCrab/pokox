import Link from 'next/link';
import type { ReactNode } from 'react';

export interface EmptyStateCta {
  href: string;
  label: ReactNode;
}

interface EmptyStateProps {
  icon?: ReactNode;
  heading: string;
  copy?: ReactNode;
  cta?: EmptyStateCta;
  /** Wired by client pages whose empty state is a filtered view: the CTA resets the filter. */
  onCtaClick?: () => void;
  /** 'panel' fits small surfaces like the Navbar notifications dropdown. */
  variant?: 'card' | 'panel';
}

/**
 * The house empty state, extracted from the games-catalog pattern:
 * a dashed card with a heading, one honest line of copy, and a single CTA.
 * Styling migrated to Tailwind utilities (OD-1 PR1); the .poko-empty classes
 * were removed from globals.css.
 */
export function EmptyState({ icon, heading, copy, cta, onCtaClick, variant = 'card' }: EmptyStateProps) {
  const panel = variant === 'panel';
  return (
    <section
      className={
        panel
          ? 'poko-empty poko-empty--panel flex flex-col items-center gap-[0.45rem] rounded-none border-none bg-transparent px-[0.9rem] py-4 text-center'
          : 'poko-empty flex flex-col items-center gap-[0.7rem] rounded-2xl border border-dashed border-border bg-surface px-[1.25rem] py-[clamp(2rem,6vw,3.5rem)] text-center'
      }
    >
      {icon && (
        <div
          className={`poko-empty-icon flex items-center justify-center rounded-full border border-border bg-elevated text-text-muted ${panel ? 'h-8 w-8' : 'h-11 w-11'}`}
          aria-hidden="true"
        >
          {icon}
        </div>
      )}
      <h2 className={`m-0 text-text ${panel ? 'text-[0.875rem]' : 'text-[1.15rem]'}`}>{heading}</h2>
      {copy && (
        <p className={`m-0 max-w-[44ch] leading-[1.6] text-text-muted ${panel ? 'text-[0.75rem]' : 'text-[0.85rem]'}`}>
          {copy}
        </p>
      )}
      {cta && (
        <Link href={cta.href} className="poko-btn poko-btn-blue mt-[0.3rem]" onClick={onCtaClick}>
          {cta.label}
        </Link>
      )}
    </section>
  );
}
