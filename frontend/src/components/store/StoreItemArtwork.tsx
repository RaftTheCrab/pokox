export function StoreItemArtwork({
  itemId,
  compact = false,
}: {
  itemId: string;
  compact?: boolean;
}) {
  if (itemId === 'spawn-pad-v1') {
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          padding: compact ? 16 : 24,
          background:
            'radial-gradient(circle at 50% 45%, rgba(51,95,255,0.22), rgba(15,17,20,0.18) 70%)',
        }}
      >
        <img
          src="/images/showcase/goal-pad.png"
          alt="Spawn Pad 3D preview"
          className="preview-contain"
          style={{
            width: '100%',
            height: '100%',
            objectFit: 'contain',
            borderRadius: 10,
          }}
        />
      </div>
    );
  }

  const iconSize = compact ? 76 : 160;

  if (itemId === 'poko-cap-red') {
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          background:
            'radial-gradient(circle at 50% 40%, rgba(220,38,38,0.22), rgba(15,17,20,0.15) 68%)',
        }}
      >
        <svg viewBox="0 0 160 120" width={iconSize} height={iconSize * 0.75} aria-hidden="true">
          <ellipse cx="80" cy="96" rx="52" ry="8" fill="rgba(0,0,0,0.42)" />
          <path
            d="M36 74 C36 38, 60 22, 84 22 C108 22, 124 38, 124 74 Z"
            fill="#dc2626"
            stroke="rgba(0,0,0,0.35)"
            strokeWidth="2"
          />
          <path
            d="M58 26 C64 46, 64 60, 62 74"
            fill="none"
            stroke="rgba(127,29,29,0.5)"
            strokeWidth="2"
          />
          <path
            d="M102 26 C96 46, 96 60, 98 74"
            fill="none"
            stroke="rgba(127,29,29,0.5)"
            strokeWidth="2"
          />
          <path
            d="M84 22 C84 22, 114 26, 121 56 C108 42, 92 32, 84 22 Z"
            fill="rgba(255,255,255,0.16)"
          />
          <path
            d="M34 72 H126 C140 72, 148 77, 145 84 C142 90, 120 88, 92 85 L34 81 C30 80, 30 72, 34 72 Z"
            fill="#b91c1c"
            stroke="rgba(0,0,0,0.38)"
            strokeWidth="2"
          />
          <circle cx="80" cy="21" r="5" fill="#991b1b" />
          <circle cx="80" cy="52" r="9" fill="#fef2f2" opacity="0.92" />
          <text
            x="80"
            y="56"
            textAnchor="middle"
            fontSize="12"
            fontWeight="800"
            fill="#b91c1c"
            fontFamily="sans-serif"
          >
            P
          </text>
        </svg>
      </div>
    );
  }

  if (itemId === 'builder-hardhat') {
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          background:
            'radial-gradient(circle at 50% 42%, rgba(234,179,8,0.22), rgba(15,17,20,0.15) 68%)',
        }}
      >
        <svg viewBox="0 0 160 120" width={iconSize} height={iconSize * 0.75} aria-hidden="true">
          <ellipse cx="80" cy="96" rx="58" ry="8" fill="rgba(0,0,0,0.42)" />
          <path
            d="M30 76 C30 38, 52 20, 80 20 C108 20, 130 38, 130 76 Z"
            fill="#eab308"
            stroke="rgba(0,0,0,0.35)"
            strokeWidth="2"
          />
          <rect
            x="70"
            y="16"
            width="20"
            height="58"
            rx="6"
            fill="#facc15"
            stroke="rgba(161,98,7,0.55)"
            strokeWidth="1.8"
          />
          <path
            d="M42 46 C46 32, 58 26, 66 26 L66 64 C52 62, 42 56, 42 46 Z"
            fill="rgba(255,255,255,0.24)"
          />
          <path
            d="M18 75 H142 C146 75, 146 84, 140 85 H20 C14 84, 14 75, 18 75 Z"
            fill="#ca8a04"
            stroke="rgba(0,0,0,0.38)"
            strokeWidth="2"
          />
          <rect x="64" y="62" width="32" height="10" rx="2" fill="#a16207" opacity="0.55" />
        </svg>
      </div>
    );
  }

  if (itemId === 'studio-hoodie') {
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          background:
            'radial-gradient(circle at 50% 42%, rgba(37,99,235,0.25), rgba(15,17,20,0.15) 68%)',
        }}
      >
        <svg viewBox="0 0 160 140" width={iconSize * 0.92} height={iconSize * 0.8} aria-hidden="true">
          <ellipse cx="80" cy="126" rx="46" ry="7" fill="rgba(0,0,0,0.42)" />
          <path
            d="M48 36 L22 58 L24 102 L42 102 L45 72 L45 118 H115 V72 L118 102 L136 102 L138 58 L112 36 C100 22, 60 22, 48 36 Z"
            fill="#2563eb"
            stroke="rgba(0,0,0,0.35)"
            strokeWidth="2"
            strokeLinejoin="round"
          />
          <path
            d="M58 34 C66 20, 94 20, 102 34 C94 48, 66 48, 58 34 Z"
            fill="#1d4ed8"
            stroke="rgba(0,0,0,0.28)"
            strokeWidth="1.8"
          />
          <line x1="72" y1="45" x2="72" y2="68" stroke="#e2e8f0" strokeWidth="2.4" strokeLinecap="round" />
          <line x1="88" y1="45" x2="88" y2="68" stroke="#e2e8f0" strokeWidth="2.4" strokeLinecap="round" />
          <rect
            x="56"
            y="84"
            width="48"
            height="24"
            rx="6"
            fill="#1d4ed8"
            stroke="rgba(0,0,0,0.24)"
            strokeWidth="1.5"
          />
          <rect x="45" y="110" width="70" height="8" rx="3" fill="#1e40af" />
          <rect x="24" y="96" width="18" height="6" rx="2" fill="#1e40af" />
          <rect x="118" y="96" width="18" height="6" rx="2" fill="#1e40af" />
        </svg>
      </div>
    );
  }

  if (itemId === 'bakery-apron') {
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          background:
            'radial-gradient(circle at 50% 42%, rgba(234,88,12,0.22), rgba(15,17,20,0.15) 68%)',
        }}
      >
        <svg viewBox="0 0 160 140" width={iconSize * 0.92} height={iconSize * 0.8} aria-hidden="true">
          <ellipse cx="80" cy="126" rx="44" ry="7" fill="rgba(0,0,0,0.42)" />
          <path
            d="M58 44 C58 14, 102 14, 102 44"
            fill="none"
            stroke="#ea580c"
            strokeWidth="6"
            strokeLinecap="round"
          />
          <path
            d="M28 74 L46 74 M132 74 L114 74"
            stroke="#ea580c"
            strokeWidth="6"
            strokeLinecap="round"
          />
          <path
            d="M54 44 H106 L112 72 L120 120 H40 L48 72 Z"
            fill="#f8fafc"
            stroke="rgba(0,0,0,0.28)"
            strokeWidth="2"
            strokeLinejoin="round"
          />
          <rect x="44" y="70" width="72" height="7" rx="3" fill="#ea580c" />
          <rect
            x="58"
            y="88"
            width="44"
            height="20"
            rx="4"
            fill="#e2e8f0"
            stroke="#cbd5e1"
            strokeWidth="1.5"
          />
          <circle cx="80" cy="58" r="6" fill="#f97316" />
        </svg>
      </div>
    );
  }

  if (itemId === 'jump-sfx-pack') {
    const bars = [20, 42, 68, 36, 78, 52, 90, 48, 72, 34, 60, 28];
    return (
      <div
        style={{
          width: '100%',
          height: '100%',
          display: 'grid',
          placeItems: 'center',
          background:
            'radial-gradient(circle at 50% 45%, rgba(22,163,74,0.22), rgba(15,17,20,0.2) 70%)',
        }}
      >
        <svg viewBox="0 0 160 110" width={iconSize} height={iconSize * 0.69} aria-hidden="true">
          {bars.map((h, i) => (
            <rect
              key={i}
              x={14 + i * 11.5}
              y={55 - h / 2}
              width="7"
              height={h}
              rx="3.5"
              fill={i % 3 === 0 ? '#4ade80' : '#16a34a'}
              opacity={0.7 + (i % 3) * 0.12}
            />
          ))}
        </svg>
      </div>
    );
  }

  return null;
}
