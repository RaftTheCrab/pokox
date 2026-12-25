import type { CSSProperties } from 'react';

export type SkeletonProps = {
  /** 'line' renders a text-height bar (the .skeleton-line style); 'block' renders a free-form shape. */
  variant?: 'line' | 'block';
  width?: number | string;
  height?: number | string;
  radius?: number | string;
  /** Narrower line (40%) for kicker/label placeholders. */
  short?: boolean;
  className?: string;
  style?: CSSProperties;
};

/**
 * Shared loading placeholder built on the .skeleton classes in globals.css
 * (which already disable the sweep under prefers-reduced-motion).
 */
export function Skeleton({
  variant = 'line',
  width,
  height,
  radius,
  short = false,
  className,
  style,
}: SkeletonProps) {
  const classes = [
    'skeleton',
    variant === 'line' ? 'skeleton-line' : '',
    short ? 'short' : '',
    className ?? '',
  ]
    .filter(Boolean)
    .join(' ');

  const sizing: CSSProperties = {
    ...(width !== undefined ? { width } : null),
    ...(height !== undefined ? { height } : null),
    ...(radius !== undefined ? { borderRadius: radius } : null),
    ...style,
  };

  return <div className={classes} style={sizing} aria-hidden="true" />;
}

/** Game-card-shaped placeholder: 16:10 visual over three body lines. */
export function SkeletonCard() {
  return (
    <div className="skeleton-card">
      <Skeleton variant="block" className="skeleton-visual" />
      <div className="skeleton-body">
        <Skeleton short />
        <Skeleton />
        <Skeleton width="72%" />
      </div>
    </div>
  );
}

/** Row-list placeholder (wallet, social, settings): avatar + two text bars + action chip. */

export function SkeletonRows({
  rows = 3,
  withAvatar = false,
  label = 'Loading',
}: {
  rows?: number;
  withAvatar?: boolean;
  label?: string;
}) {
  return (
    <section
      className="poko-card"
      aria-busy="true"
      aria-label={label}
      style={{ overflow: 'hidden', borderRadius: 8 }}
    >
      {Array.from({ length: rows }).map((_, i) => (
        <div key={i} className="settings-row">
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flex: 1, minWidth: 0 }}>
            {withAvatar && <Skeleton variant="block" width={40} height={40} radius={20} />}
            <div style={{ display: 'flex', flexDirection: 'column', gap: 7, flex: 1, maxWidth: 300 }}>
              <Skeleton variant="block" width={i === 0 ? '48%' : i % 2 === 1 ? '62%' : '42%'} height={13} />
              <Skeleton variant="block" width={i === 0 ? '72%' : '56%'} height={11} />
            </div>
          </div>
          <Skeleton variant="block" width={78} height={32} radius={8} />
        </div>
      ))}
    </section>
  );
}

/** Card-grid placeholder (inventory, communities, messages). */
export function SkeletonCards({
  count = 4,
  label = 'Loading',
}: {
  count?: number;
  label?: string;
}) {
  return (
    <div
      aria-busy="true"
      aria-label={label}
      style={{
        display: 'grid',
        gridTemplateColumns: 'repeat(auto-fill, minmax(220px, 1fr))',
        gap: '0.9rem',
      }}
    >
      {Array.from({ length: count }).map((_, i) => (
        <div
          key={i}
          className="poko-card"
          style={{
            borderRadius: 8,
            padding: '1rem 1.15rem',
            display: 'flex',
            flexDirection: 'column',
            gap: '0.65rem',
          }}
        >
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.7rem' }}>
            <Skeleton variant="block" width={40} height={40} radius={10} />
            <div style={{ display: 'flex', flexDirection: 'column', gap: 6, flex: 1 }}>
              <Skeleton variant="block" width="70%" height={13} />
              <Skeleton variant="block" width="45%" height={10} />
            </div>
          </div>
          <Skeleton variant="block" width="92%" height={11} />
          <Skeleton variant="block" width="64%" height={11} />
        </div>
      ))}
    </div>
  );
}

/** Wide banner placeholder (studio hub header row). */
export function SkeletonBanner({ label = 'Loading' }: { label?: string }) {
  return (
    <section
      className="poko-card"
      aria-busy="true"
      aria-label={label}
      style={{
        borderRadius: 14,
        padding: '1.5rem',
        display: 'flex',
        alignItems: 'center',
        justifyContent: 'space-between',
        gap: '1rem',
        flexWrap: 'wrap',
      }}
    >
      <div style={{ display: 'flex', flexDirection: 'column', gap: 8, flex: 1, minWidth: 200 }}>
        <Skeleton variant="block" width="38%" height={16} />
        <Skeleton variant="block" width="68%" height={12} />
      </div>
      <Skeleton variant="block" width={92} height={34} radius={8} />
    </section>
  );
}
