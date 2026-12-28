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
    // Rows/banner wrappers migrated to Tailwind utilities (OD-1 PR1); the
    // .skeleton classes and their reduced-motion CSS contract are untouched.
    <section
      className="poko-card overflow-hidden rounded-md"
      aria-busy="true"
      aria-label={label}
    >
      {Array.from({ length: rows }).map((_, i) => (
        <div key={i} className="settings-row">
          <div className="flex min-w-0 flex-1 items-center gap-3">
            {withAvatar && <Skeleton variant="block" width={40} height={40} radius={20} />}
            <div className="flex max-w-[300px] flex-1 flex-col gap-[7px]">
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
      className="grid grid-cols-[repeat(auto-fill,minmax(220px,1fr))] gap-[0.9rem]"
    >
      {Array.from({ length: count }).map((_, i) => (
        <div
          key={i}
          className="poko-card flex flex-col gap-[0.65rem] rounded-md px-[1.15rem] py-4"
        >
          <div className="flex items-center gap-[0.7rem]">
            <Skeleton variant="block" width={40} height={40} radius={10} />
            <div className="flex flex-1 flex-col gap-1.5">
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
      className="poko-card flex flex-wrap items-center justify-between gap-4 rounded-[14px] p-6"
      aria-busy="true"
      aria-label={label}
    >
      <div className="flex min-w-[200px] flex-1 flex-col gap-2">
        <Skeleton variant="block" width="38%" height={16} />
        <Skeleton variant="block" width="68%" height={12} />
      </div>
      <Skeleton variant="block" width={92} height={34} radius={8} />
    </section>
  );
}
