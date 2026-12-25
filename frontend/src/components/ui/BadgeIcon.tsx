export function VerifiedBadge({ size = 16 }: { size?: number }) {
  return (
    <span className="poko-badge-wrap" data-tooltip="Verified" tabIndex={0} aria-label="Verified">
      <svg
        width={size}
        height={size}
        viewBox="0 0 24 24"
        fill="none"
        role="img"
        aria-label="Verified"
        style={{ display: 'block' }}
      >
        <path
          d="M12 1.8l2.55 2.02 3.24-.32.87 3.14 2.9 1.5-.83 3.15.83 3.15-2.9 1.5-.87 3.14-3.24-.32L12 20.78l-2.55-2.02-3.24.32-.87-3.14-2.9-1.5.83-3.15-.83-3.15 2.9-1.5.87-3.14 3.24.32L12 1.8z"
          fill="#335fff"
        />
        <path
          d="M8.5 11.7l2.3 2.3 4.8-4.8"
          stroke="#ffffff"
          strokeWidth="2.2"
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </svg>
    </span>
  );
}

export function AdminBadge({ size = 16 }: { size?: number }) {
  return (
    <span className="poko-badge-wrap" data-tooltip="Administrator" tabIndex={0} aria-label="Administrator">
      <svg
        width={size}
        height={size}
        viewBox="0 0 24 24"
        fill="none"
        role="img"
        aria-label="Administrator"
        style={{ display: 'block' }}
      >
        <path
          d="M12 2L4 5.2v6c0 5.05 3.4 9.7 8 10.8 4.6-1.1 8-5.75 8-10.8v-6L12 2z"
          fill="#e53935"
        />
        <path
          d="M12 4.3L6 6.7v4.5c0 3.7 2.4 7.2 6 8.3 3.6-1.1 6-4.6 6-8.3V6.7L12 4.3z"
          fill="#991b1b"
          opacity="0.45"
        />
        <path
          d="M8.5 14.5l-.8-5.2L10.3 11l1.7-3.2 1.7 3.2 2.6-1.7-.8 5.2H8.5z"
          fill="#ffffff"
        />
      </svg>
    </span>
  );
}

export function DeveloperBadge({ size = 16 }: { size?: number }) {
  return (
    <span className="poko-badge-wrap" data-tooltip="Developer" tabIndex={0} aria-label="Developer">
      <svg
        width={size}
        height={size}
        viewBox="0 0 24 24"
        fill="none"
        role="img"
        aria-label="Developer"
        style={{ display: 'block' }}
      >
        <path d="M12 2L20.66 7v10L12 22l-8.66-5V7L12 2z" fill="#00b06f" />
        <path d="M12 2L20.66 7 12 12 3.34 7 12 2z" fill="#ffffff" opacity="0.28" />
        <path d="M12 12l8.66-5v10L12 22V12z" fill="#000000" opacity="0.18" />
        <path
          d="M9.6 10.2L7 12.2l2.6 2M14.4 10.2L17 12.2l-2.6 2"
          stroke="#ffffff"
          strokeWidth="2"
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </svg>
    </span>
  );
}

export function CreatorStarBadge({ size = 16 }: { size?: number }) {
  return (
    <span className="poko-badge-wrap" data-tooltip="Content Creator" tabIndex={0} aria-label="Content Creator">
      <svg
        width={size}
        height={size}
        viewBox="0 0 24 24"
        fill="none"
        role="img"
        aria-label="Content Creator"
        style={{ display: 'block' }}
      >
        <circle cx="12" cy="12" r="10" fill="#7c3aed" />
        <path
          d="M12 5.4l1.95 4.02 4.43.62-3.22 3.12.78 4.41L12 15.46l-3.94 2.11.78-4.41-3.22-3.12 4.43-.62L12 5.4z"
          fill="#ffffff"
        />
      </svg>
    </span>
  );
}

export type UserBadge = 'verified' | 'admin' | 'developer' | 'creator';

export function UserBadgeIcon({ badge, size = 16 }: { badge: UserBadge; size?: number }) {
  switch (badge) {
    case 'verified':
      return <VerifiedBadge size={size} />;
    case 'admin':
      return <AdminBadge size={size} />;
    case 'developer':
      return <DeveloperBadge size={size} />;
    case 'creator':
      return <CreatorStarBadge size={size} />;
  }
}

/**
 * Polished circular collector medallions for Achievements & Badges (Roblox-style).
 * Earned milestone achievements appear in Profile & Inventory only — they do
 * NOT grant an inline badge next to the username (only the 4 official role
 * badges above do).
 */
export function AchievementIcon({
  id,
  size = 64,
  earned = true,
}: {
  id: string;
  size?: number;
  earned?: boolean;
}) {
  const presets: Record<
    string,
    {
      ringOuter: string;
      ringInner: string;
      bgTop: string;
      bgBottom: string;
      glow: string;
      glyph: 'verified' | 'admin' | 'developer' | 'creator' | 'spark' | 'hammer' | 'users' | 'globe' | 'trophy';
    }
  > = {
    verified: {
      ringOuter: '#93c5fd',
      ringInner: '#1d4ed8',
      bgTop: '#3b82f6',
      bgBottom: '#1e3a8a',
      glow: 'rgba(59, 130, 246, 0.35)',
      glyph: 'verified',
    },
    admin: {
      ringOuter: '#fca5a5',
      ringInner: '#991b1b',
      bgTop: '#ef4444',
      bgBottom: '#7f1d1d',
      glow: 'rgba(239, 68, 68, 0.35)',
      glyph: 'admin',
    },
    developer: {
      ringOuter: '#6ee7b7',
      ringInner: '#047857',
      bgTop: '#10b981',
      bgBottom: '#064e3b',
      glow: 'rgba(16, 185, 129, 0.35)',
      glyph: 'developer',
    },
    creator: {
      ringOuter: '#ddd6fe',
      ringInner: '#6d28d9',
      bgTop: '#8b5cf6',
      bgBottom: '#4c1d95',
      glow: 'rgba(139, 92, 246, 0.35)',
      glyph: 'creator',
    },
    'visits-10': {
      ringOuter: '#fde68a',
      ringInner: '#b45309',
      bgTop: '#f59e0b',
      bgBottom: '#78350f',
      glow: 'rgba(245, 158, 11, 0.32)',
      glyph: 'spark',
    },
    'visits-50': {
      ringOuter: '#a5f3fc',
      ringInner: '#0e7490',
      bgTop: '#06b6d4',
      bgBottom: '#164e63',
      glow: 'rgba(6, 182, 212, 0.32)',
      glyph: 'hammer',
    },
    'visits-100': {
      ringOuter: '#c7d2fe',
      ringInner: '#4338ca',
      bgTop: '#6366f1',
      bgBottom: '#312e81',
      glow: 'rgba(99, 102, 241, 0.32)',
      glyph: 'users',
    },
    'visits-250': {
      ringOuter: '#99f6e4',
      ringInner: '#0f766e',
      bgTop: '#14b8a6',
      bgBottom: '#134e4a',
      glow: 'rgba(20, 184, 166, 0.32)',
      glyph: 'globe',
    },
    'visits-500': {
      ringOuter: '#fef08a',
      ringInner: '#a16207',
      bgTop: '#eab308',
      bgBottom: '#713f12',
      glow: 'rgba(234, 179, 8, 0.38)',
      glyph: 'trophy',
    },
  };

  const p = presets[id] ?? {
    ringOuter: '#9ca3af',
    ringInner: '#374151',
    bgTop: '#6b7280',
    bgBottom: '#1f2937',
    glow: 'rgba(156, 163, 175, 0.25)',
    glyph: 'spark' as const,
  };

  const stateKey = earned ? 'on' : 'off';
  const ringId = `poko-ring-${id}-${stateKey}`;
  const bgId = `poko-bg-${id}-${stateKey}`;
  const glossId = `poko-gloss-${id}-${stateKey}`;

  return (
    <svg
      width={size}
      height={size}
      viewBox="0 0 100 100"
      role="img"
      aria-label={id}
      style={{
        display: 'block',
        flexShrink: 0,
        filter: earned
          ? `drop-shadow(0 4px 12px ${p.glow})`
          : 'saturate(0.68) opacity(0.78)',
      }}
    >
      <defs>
        <linearGradient id={ringId} x1="0%" y1="0%" x2="100%" y2="100%">
          <stop offset="0%" stopColor={p.ringOuter} />
          <stop offset="50%" stopColor={p.bgTop} />
          <stop offset="100%" stopColor={p.ringInner} />
        </linearGradient>
        <radialGradient id={bgId} cx="50%" cy="32%" r="72%">
          <stop offset="0%" stopColor={p.bgTop} />
          <stop offset="100%" stopColor={p.bgBottom} />
        </radialGradient>
        <linearGradient id={glossId} x1="0%" y1="0%" x2="0%" y2="100%">
          <stop offset="0%" stopColor="#ffffff" stopOpacity={earned ? '0.46' : '0.28'} />
          <stop offset="100%" stopColor="#ffffff" stopOpacity="0" />
        </linearGradient>
      </defs>

      {/* Beveled metallic outer ring */}
      <circle cx="50" cy="50" r="47" fill={`url(#${ringId})`} />
      {/* Inner dark groove */}
      <circle cx="50" cy="50" r="41" fill="rgba(0,0,0,0.3)" />
      {/* Main radial medallion face */}
      <circle cx="50" cy="50" r="39" fill={`url(#${bgId})`} />

      {/* Subtle sunburst rays */}
      <g opacity={earned ? '0.18' : '0.09'} fill="#ffffff">
        <polygon points="50,50 42,11 58,11" />
        <polygon points="50,50 89,42 89,58" />
        <polygon points="50,50 58,89 42,89" />
        <polygon points="50,50 11,58 11,42" />
        <polygon points="50,50 22,18 33,12" />
        <polygon points="50,50 78,18 88,28" />
        <polygon points="50,50 78,82 67,88" />
        <polygon points="50,50 22,82 12,72" />
      </g>

      {/* Glossy top arc reflection */}
      <ellipse cx="50" cy="29" rx="26" ry="13" fill={`url(#${glossId})`} />

      {/* Subtle crisp inner stitch ring */}
      <circle cx="50" cy="50" r="34" fill="none" stroke="rgba(255,255,255,0.28)" strokeWidth="1.2" strokeDasharray="3 3" />

      {/* Centered Emblem */}
      <g transform="translate(26, 26) scale(2)" fill="none" strokeLinecap="round" strokeLinejoin="round">
        {p.glyph === 'verified' && (
          <>
            <path d="M12 2.2l2.4 1.9 3-.3.8 3 2.7 1.4-.7 3 .7 3-2.7 1.4-.8 3-3-.3L12 20.3l-2.4-1.9-3 .3-.8-3L3.1 14.3l.7-3-.7-3 2.7-1.4.8-3 3 .3L12 2.2z" fill="#ffffff" />
            <path d="M8.6 11.4l2.2 2.2 4.6-4.6" stroke={p.bgBottom} strokeWidth="2.3" />
          </>
        )}
        {p.glyph === 'admin' && (
          <>
            <path d="M12 2.4L4.6 5.4v5.8c0 4.8 3.2 9.2 7.4 10.3 4.2-1.1 7.4-5.5 7.4-10.3V5.4L12 2.4z" fill="#ffffff" />
            <path d="M8.8 14.2l-.7-4.8 2.3 1.5L12 8l1.6 2.9 2.3-1.5-.7 4.8H8.8z" fill={p.bgBottom} />
          </>
        )}
        {p.glyph === 'developer' && (
          <>
            <path d="M12 2.5L20 7.1v9.8L12 21.5 4 16.9V7.1L12 2.5z" fill="#ffffff" />
            <path d="M9.6 10.2L7 12l2.6 1.8M14.4 10.2L17 12l-2.6 1.8" stroke={p.bgBottom} strokeWidth="2.1" />
          </>
        )}
        {p.glyph === 'creator' && (
          <path d="M12 3.2l2.6 5.3 5.9.8-4.3 4.2 1 5.9L12 16.6l-5.2 2.8 1-5.9-4.3-4.2 5.9-.8L12 3.2z" fill="#ffffff" />
        )}
        {p.glyph === 'spark' && (
          <path d="M12 2.5l2.5 6.8 6.8 2.5-6.8 2.5L12 21l-2.5-6.7L2.7 11.8l6.8-2.5L12 2.5z" fill="#ffffff" />
        )}
        {p.glyph === 'hammer' && (
          <>
            <path d="M14.2 3.8l6 6-3 3-6-6 3-3z" fill="#ffffff" />
            <path d="M11 10l-6.8 6.8 3 3L14 13" stroke="#ffffff" strokeWidth="2.2" />
          </>
        )}
        {p.glyph === 'users' && (
          <g stroke="#ffffff" strokeWidth="1.9">
            <circle cx="9.2" cy="9" r="3" fill="#ffffff" stroke="none" />
            <path d="M3.5 18.8c0-3 2.5-5 5.7-5s5.7 2 5.7 5" fill="#ffffff" stroke="none" />
            <circle cx="16.8" cy="10.2" r="2.2" fill="#ffffff" stroke="none" opacity="0.85" />
            <path d="M16.8 14c2.1.3 3.7 1.7 3.7 3.8" strokeWidth="2" />
          </g>
        )}
        {p.glyph === 'globe' && (
          <g stroke="#ffffff" strokeWidth="1.9">
            <circle cx="12" cy="12" r="8.6" />
            <path d="M3.8 9.2h16.4M3.8 14.8h16.4" />
            <path d="M12 3.4a12 12 0 000 17.2M12 3.4a12 12 0 010 17.2" />
          </g>
        )}
        {p.glyph === 'trophy' && (
          <>
            <path d="M7.5 4.2h9v5.2a4.5 4.5 0 01-9 0V4.2z" fill="#ffffff" />
            <path d="M7.5 6.4H5a2.1 2.1 0 002.1 4.2h.4M16.5 6.4H19a2.1 2.1 0 01-2.1 4.2h-.4" stroke="#ffffff" strokeWidth="1.9" />
            <path d="M12 13.8v4.2M8.4 20h7.2" stroke="#ffffff" strokeWidth="2.2" />
          </>
        )}
      </g>
    </svg>
  );
}
