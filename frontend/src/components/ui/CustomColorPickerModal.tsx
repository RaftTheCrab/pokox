'use client';

import { useCallback, useEffect, useRef, useState } from 'react';

interface Hsv {
  h: number; // 0..360
  s: number; // 0..1
  v: number; // 0..1
}

function clamp(n: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, n));
}

function hexToRgb(hex: string): { r: number; g: number; b: number } {
  const clean = hex.replace('#', '');
  const full = clean.length === 3 ? clean.split('').map((c) => c + c).join('') : clean;
  const num = parseInt(full, 16);
  if (Number.isNaN(num)) return { r: 51, g: 95, b: 255 };
  return { r: (num >> 16) & 255, g: (num >> 8) & 255, b: num & 255 };
}

function rgbToHex(r: number, g: number, b: number): string {
  const to = (v: number) => clamp(Math.round(v), 0, 255).toString(16).padStart(2, '0');
  return `#${to(r)}${to(g)}${to(b)}`;
}

function rgbToHsv(r: number, g: number, b: number): Hsv {
  const rn = r / 255;
  const gn = g / 255;
  const bn = b / 255;
  const max = Math.max(rn, gn, bn);
  const min = Math.min(rn, gn, bn);
  const d = max - min;
  let h = 0;
  if (d !== 0) {
    if (max === rn) h = ((gn - bn) / d) % 6;
    else if (max === gn) h = (bn - rn) / d + 2;
    else h = (rn - gn) / d + 4;
    h *= 60;
    if (h < 0) h += 360;
  }
  const s = max === 0 ? 0 : d / max;
  return { h, s, v: max };
}

function hsvToRgb(h: number, s: number, v: number): { r: number; g: number; b: number } {
  const c = v * s;
  const x = c * (1 - Math.abs(((h / 60) % 2) - 1));
  const m = v - c;
  let rp = 0;
  let gp = 0;
  let bp = 0;
  if (h < 60) {
    rp = c; gp = x;
  } else if (h < 120) {
    rp = x; gp = c;
  } else if (h < 180) {
    gp = c; bp = x;
  } else if (h < 240) {
    gp = x; bp = c;
  } else if (h < 300) {
    rp = x; bp = c;
  } else {
    rp = c; bp = x;
  }
  return {
    r: Math.round((rp + m) * 255),
    g: Math.round((gp + m) * 255),
    b: Math.round((bp + m) * 255),
  };
}

export function CustomColorPickerModal({
  open,
  title,
  value,
  onChange,
  onClose,
}: {
  open: boolean;
  title: string;
  value: string;
  onChange: (hex: string) => void;
  onClose: () => void;
}) {
  const [hsv, setHsv] = useState<Hsv>(() => {
    const { r, g, b } = hexToRgb(value);
    return rgbToHsv(r, g, b);
  });
  const [hexDraft, setHexDraft] = useState(value.toUpperCase());
  const svRef = useRef<HTMLDivElement | null>(null);
  const hueRef = useRef<HTMLDivElement | null>(null);
  const draggingSv = useRef(false);
  const draggingHue = useRef(false);

  useEffect(() => {
    if (!open) return;
    const { r, g, b } = hexToRgb(value);
    setHsv(rgbToHsv(r, g, b));
    setHexDraft(value.toUpperCase());
  }, [open, value]);

  useEffect(() => {
    if (!open) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') onClose();
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [open, onClose]);

  const emitHsv = useCallback(
    (next: Hsv) => {
      setHsv(next);
      const { r, g, b } = hsvToRgb(next.h, next.s, next.v);
      const hex = rgbToHex(r, g, b);
      setHexDraft(hex.toUpperCase());
      onChange(hex);
    },
    [onChange],
  );

  const updateSvFromClient = useCallback(
    (clientX: number, clientY: number) => {
      const el = svRef.current;
      if (!el) return;
      const rect = el.getBoundingClientRect();
      const s = clamp((clientX - rect.left) / rect.width, 0, 1);
      const v = clamp(1 - (clientY - rect.top) / rect.height, 0, 1);
      emitHsv({ h: hsv.h, s, v });
    },
    [emitHsv, hsv.h],
  );

  const updateHueFromClient = useCallback(
    (clientX: number) => {
      const el = hueRef.current;
      if (!el) return;
      const rect = el.getBoundingClientRect();
      const h = clamp(((clientX - rect.left) / rect.width) * 360, 0, 359.9);
      emitHsv({ h, s: hsv.s, v: hsv.v });
    },
    [emitHsv, hsv.s, hsv.v],
  );

  useEffect(() => {
    const onMove = (e: PointerEvent) => {
      if (draggingSv.current) updateSvFromClient(e.clientX, e.clientY);
      if (draggingHue.current) updateHueFromClient(e.clientX);
    };
    const onUp = () => {
      draggingSv.current = false;
      draggingHue.current = false;
    };
    window.addEventListener('pointermove', onMove);
    window.addEventListener('pointerup', onUp);
    return () => {
      window.removeEventListener('pointermove', onMove);
      window.removeEventListener('pointerup', onUp);
    };
  }, [updateSvFromClient, updateHueFromClient]);

  if (!open) return null;

  const rgb = hsvToRgb(hsv.h, hsv.s, hsv.v);
  const currentHex = rgbToHex(rgb.r, rgb.g, rgb.b);
  const pureHue = hsvToRgb(hsv.h, 1, 1);
  const pureHueCss = `rgb(${pureHue.r}, ${pureHue.g}, ${pureHue.b})`;

  function handleRgbInput(channel: 'r' | 'g' | 'b', raw: string) {
    const n = clamp(parseInt(raw || '0', 10) || 0, 0, 255);
    const nextRgb = { ...rgb, [channel]: n };
    const nextHsv = rgbToHsv(nextRgb.r, nextRgb.g, nextRgb.b);
    setHsv(nextHsv);
    const hex = rgbToHex(nextRgb.r, nextRgb.g, nextRgb.b);
    setHexDraft(hex.toUpperCase());
    onChange(hex);
  }

  function handleHexInput(raw: string) {
    setHexDraft(raw.toUpperCase());
    const cleaned = raw.trim().startsWith('#') ? raw.trim() : `#${raw.trim()}`;
    if (/^#[0-9a-fA-F]{6}$/.test(cleaned)) {
      const nextRgb = hexToRgb(cleaned);
      setHsv(rgbToHsv(nextRgb.r, nextRgb.g, nextRgb.b));
      onChange(cleaned.toLowerCase());
    }
  }

  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-label={title}
      onClick={onClose}
      style={{
        position: 'fixed',
        inset: 0,
        zIndex: 1250,
        display: 'flex',
        alignItems: 'center',
        justifyContent: 'center',
        padding: '1rem',
        background: 'rgba(0, 0, 0, 0.5)',
        backdropFilter: 'blur(3px)',
      }}
    >
      <div
        className="poko-animate-in"
        onClick={(e) => e.stopPropagation()}
        style={{
          width: '100%',
          maxWidth: 340,
          borderRadius: 12,
          background: 'var(--poko-surface-hover)',
          border: '1px solid var(--poko-border)',
          boxShadow: '0 4px 16px rgba(0, 0, 0, 0.45)',
          padding: '1.15rem',
          display: 'flex',
          flexDirection: 'column',
          gap: '0.9rem',
        }}
      >
        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
          <h2 style={{ margin: 0, fontSize: '1rem', fontWeight: 700 }}>{title}</h2>
          <button type="button" aria-label="Close" onClick={onClose} className="poko-icon-btn">
            ×
          </button>
        </div>

        {/* 2D Saturation / Brightness square */}
        <div
          ref={svRef}
          onPointerDown={(e) => {
            draggingSv.current = true;
            updateSvFromClient(e.clientX, e.clientY);
          }}
          style={{
            position: 'relative',
            width: '100%',
            height: 190,
            borderRadius: 8,
            cursor: 'crosshair',
            touchAction: 'none',
            backgroundColor: pureHueCss,
            backgroundImage:
              'linear-gradient(to top, #000, rgba(0,0,0,0)), linear-gradient(to right, #fff, rgba(255,255,255,0))',
            boxShadow: 'inset 0 0 0 1px rgba(255,255,255,0.1)',
          }}
        >
          <span
            aria-hidden="true"
            style={{
              position: 'absolute',
              left: `${hsv.s * 100}%`,
              top: `${(1 - hsv.v) * 100}%`,
              width: 16,
              height: 16,
              borderRadius: '50%',
              border: '2px solid #ffffff',
              boxShadow: '0 0 0 1.5px rgba(0,0,0,0.65)',
              transform: 'translate(-50%, -50%)',
              background: currentHex,
              pointerEvents: 'none',
            }}
          />
        </div>

        {/* Rainbow Hue slider bar */}
        <div
          ref={hueRef}
          onPointerDown={(e) => {
            draggingHue.current = true;
            updateHueFromClient(e.clientX);
          }}
          style={{
            position: 'relative',
            width: '100%',
            height: 16,
            borderRadius: 999,
            cursor: 'pointer',
            touchAction: 'none',
            background:
              'linear-gradient(to right, #ff0000 0%, #ffff00 17%, #00ff00 33%, #00ffff 50%, #0000ff 67%, #ff00ff 83%, #ff0000 100%)',
          }}
        >
          <span
            aria-hidden="true"
            style={{
              position: 'absolute',
              left: `${(hsv.h / 360) * 100}%`,
              top: '50%',
              width: 18,
              height: 18,
              borderRadius: '50%',
              border: '2px solid #ffffff',
              boxShadow: '0 1px 4px rgba(0,0,0,0.6)',
              transform: 'translate(-50%, -50%)',
              background: pureHueCss,
              pointerEvents: 'none',
            }}
          />
        </div>

        {/* Live swatch + HEX */}
        <div style={{ display: 'flex', alignItems: 'center', gap: '0.6rem' }}>
          <span
            aria-hidden="true"
            style={{
              width: 36,
              height: 36,
              borderRadius: 8,
              background: currentHex,
              border: '1px solid rgba(255,255,255,0.16)',
              flexShrink: 0,
            }}
          />
          <input
            type="text"
            value={hexDraft}
            onChange={(e) => handleHexInput(e.target.value)}
            maxLength={7}
            aria-label="HEX color"
            className="poko-input"
            style={{ flex: 1, height: 36, fontFamily: 'monospace', fontSize: '0.84rem', textTransform: 'uppercase' }}
          />
        </div>

        {/* RGB inputs */}
        <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: '0.5rem' }}>
          {(['r', 'g', 'b'] as const).map((ch) => (
            <label key={ch} style={{ display: 'flex', flexDirection: 'column', gap: 3 }}>
              <span style={{ fontSize: '0.68rem', fontWeight: 700, color: 'var(--poko-text-dim)', textTransform: 'uppercase' }}>
                {ch}
              </span>
              <input
                type="number"
                min={0}
                max={255}
                value={rgb[ch]}
                onChange={(e) => handleRgbInput(ch, e.target.value)}
                className="poko-input"
                style={{ width: '100%', height: 32, padding: '0 0.5rem', fontSize: '0.8rem', fontVariantNumeric: 'tabular-nums' }}
              />
            </label>
          ))}
        </div>

        <button type="button" onClick={onClose} className="poko-btn poko-btn-blue" style={{ width: '100%', height: 36 }}>
          Done
        </button>
      </div>
    </div>
  );
}
