export function PokoAvatarPreview({
  headColor = '#facc15',
  torsoColor = '#3b82f6',
  armsColor = '#facc15',
  legsColor = '#1f2937',
  equippedIds = [],
  rotation = 0,
  mode = '3D',
  size = 220,
}: {
  headColor?: string;
  torsoColor?: string;
  armsColor?: string;
  legsColor?: string;
  equippedIds?: string[];
  rotation?: number;
  mode?: '2D' | '3D';
  size?: number;
}) {
  const angle = mode === '3D' ? rotation : 0;
  const rad = (angle * Math.PI) / 180;
  const sideDepth = mode === '3D' ? Math.sin(rad) * 12 : 0;
  const faceShift = mode === '3D' ? Math.sin(rad) * 7 : 0;

  const hasRedCap = equippedIds.includes('poko-cap-red');
  const hasHardhat = equippedIds.includes('builder-hardhat');
  const hasHoodie = equippedIds.includes('studio-hoodie');
  const hasApron = equippedIds.includes('bakery-apron');

  const effectiveTorso = hasHoodie ? '#2563eb' : torsoColor;
  const effectiveArms = hasHoodie ? '#1d4ed8' : armsColor;

  return (
    <svg
      viewBox="0 0 220 244"
      width="100%"
      height={size}
      role="img"
      aria-label="Poko Avatar Preview"
      style={{ display: 'block', userSelect: 'none' }}
    >
      <defs>
        <radialGradient id="pokoFloorShadow" cx="50%" cy="50%" r="50%">
          <stop offset="0%" stopColor="rgba(0,0,0,0.5)" />
          <stop offset="100%" stopColor="rgba(0,0,0,0)" />
        </radialGradient>
        <linearGradient id="pokoTopLight" x1="0" y1="0" x2="0" y2="1">
          <stop offset="0%" stopColor="rgba(255,255,255,0.22)" />
          <stop offset="45%" stopColor="rgba(255,255,255,0.03)" />
          <stop offset="100%" stopColor="rgba(0,0,0,0.24)" />
        </linearGradient>
      </defs>

      <ellipse cx="110" cy="216" rx="56" ry="11" fill="url(#pokoFloorShadow)" />

      {/* 2.5D side extrusion shadows when rotated */}
      {Math.abs(sideDepth) > 0.5 && (
        <g opacity={0.45}>
          <rect
            x={81 + (sideDepth > 0 ? -sideDepth : 26)}
            y="140"
            width={Math.abs(sideDepth)}
            height="64"
            rx="2"
            fill="#090d16"
          />
          <rect
            x={113 + (sideDepth > 0 ? -sideDepth : 26)}
            y="140"
            width={Math.abs(sideDepth)}
            height="64"
            rx="2"
            fill="#090d16"
          />
          <rect
            x={78 + (sideDepth > 0 ? -sideDepth : 64)}
            y="72"
            width={Math.abs(sideDepth)}
            height="64"
            rx="3"
            fill="#090d16"
          />
          <rect
            x={87 + (sideDepth > 0 ? -sideDepth * 0.85 : 46)}
            y="22"
            width={Math.abs(sideDepth * 0.85)}
            height="44"
            rx="4"
            fill="#090d16"
          />
        </g>
      )}

      {/* Legs */}
      <g>
        <rect x="81" y="138" width="26" height="66" rx="4" fill={legsColor} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="81" y="138" width="26" height="66" rx="4" fill="url(#pokoTopLight)" />
        <rect x="113" y="138" width="26" height="66" rx="4" fill={legsColor} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="113" y="138" width="26" height="66" rx="4" fill="url(#pokoTopLight)" />
      </g>

      {/* Arms */}
      <g>
        <rect x="47" y="74" width="25" height="62" rx="4" fill={effectiveArms} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="47" y="74" width="25" height="62" rx="4" fill="url(#pokoTopLight)" />
        <rect x="148" y="74" width="25" height="62" rx="4" fill={effectiveArms} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="148" y="74" width="25" height="62" rx="4" fill="url(#pokoTopLight)" />
      </g>

      {/* Torso */}
      <g>
        <rect x="78" y="72" width="64" height="64" rx="5" fill={effectiveTorso} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="78" y="72" width="64" height="64" rx="5" fill="url(#pokoTopLight)" />
        <line x1="80" y1="74" x2="140" y2="74" stroke="rgba(255,255,255,0.22)" strokeWidth="1" />

        {hasHoodie && (
          <g>
            <path d="M96 72 Q110 84 124 72" fill="none" stroke="#1e3a8a" strokeWidth="3" />
            <rect x="92" y="108" width="36" height="20" rx="4" fill="#1d4ed8" stroke="rgba(0,0,0,0.25)" strokeWidth="1.2" />
            <line x1="103" y1="78" x2="103" y2="94" stroke="#e2e8f0" strokeWidth="1.5" strokeLinecap="round" />
            <line x1="117" y1="78" x2="117" y2="94" stroke="#e2e8f0" strokeWidth="1.5" strokeLinecap="round" />
          </g>
        )}

        {hasApron && (
          <g>
            <path d="M90 78 H130 V134 H90 Z" fill="#f8fafc" stroke="rgba(0,0,0,0.25)" strokeWidth="1.5" />
            <rect x="99" y="102" width="22" height="14" rx="2" fill="#e2e8f0" stroke="#cbd5e1" strokeWidth="1" />
          </g>
        )}
      </g>

      {/* Head & Face */}
      <g>
        <rect x="87" y="22" width="46" height="44" rx="8" fill={headColor} stroke="rgba(0,0,0,0.4)" strokeWidth="1.8" />
        <rect x="87" y="22" width="46" height="44" rx="8" fill="url(#pokoTopLight)" />

        <g transform={`translate(${faceShift}, 0)`}>
          <circle cx="101" cy="41" r="3.1" fill="#111827" />
          <circle cx="119" cy="41" r="3.1" fill="#111827" />
          <circle cx="102" cy="39.8" r="0.9" fill="#ffffff" opacity="0.85" />
          <circle cx="120" cy="39.8" r="0.9" fill="#ffffff" opacity="0.85" />
          <path
            d="M 101 51 Q 110 57 119 51"
            fill="none"
            stroke="#111827"
            strokeWidth="2.4"
            strokeLinecap="round"
          />
        </g>

        {hasRedCap && (
          <g>
            <path d="M84 26 Q110 9 136 26 Z" fill="#dc2626" stroke="rgba(0,0,0,0.4)" strokeWidth="1.6" />
            <rect x="82" y="24" width="60" height="5.5" rx="2.5" fill="#b91c1c" stroke="rgba(0,0,0,0.3)" strokeWidth="1" />
            <circle cx="110" cy="18" r="2.2" fill="#f8fafc" opacity="0.85" />
          </g>
        )}

        {hasHardhat && (
          <g>
            <path d="M82 26 Q110 7 138 26 Z" fill="#eab308" stroke="rgba(0,0,0,0.4)" strokeWidth="1.6" />
            <rect x="106" y="14" width="8" height="10" rx="2" fill="#facc15" />
            <rect x="79" y="24" width="62" height="5.5" rx="2.5" fill="#ca8a04" stroke="rgba(0,0,0,0.3)" strokeWidth="1" />
          </g>
        )}
      </g>
    </svg>
  );
}
