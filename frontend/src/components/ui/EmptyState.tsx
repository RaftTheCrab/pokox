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
 */
export function EmptyState({ icon, heading, copy, cta, onCtaClick, variant = 'card' }: EmptyStateProps) {
  const classes = ['poko-empty', variant === 'panel' ? 'poko-empty--panel' : '']
    .filter(Boolean)
    .join(' ');
  return (
    <section className={classes}>
      {icon && (
        <div className="poko-empty-icon" aria-hidden="true">
          {icon}
        </div>
      )}
      <h2>{heading}</h2>
      {copy && <p>{copy}</p>}
      {cta && (
        <Link href={cta.href} className="poko-btn poko-btn-blue" onClick={onCtaClick}>
          {cta.label}
        </Link>
      )}
    </section>
  );
}
