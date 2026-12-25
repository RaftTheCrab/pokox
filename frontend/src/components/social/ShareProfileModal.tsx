'use client';

import { useEffect, useState } from 'react';
import QRCode from 'qrcode';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { UserBadgeIcon, type UserBadge } from '@/components/ui/BadgeIcon';
import type { AvatarColors } from '@/lib/player/avatar';

export function ShareProfileModal({
  open,
  onClose,
  username,
  profileUrl,
  colors,
  badges = [],
}: {
  open: boolean;
  onClose: () => void;
  username: string;
  profileUrl: string;
  colors?: AvatarColors;
  badges?: UserBadge[];
}) {
  const [qrDataUrl, setQrDataUrl] = useState<string | null>(null);
  const [copied, setCopied] = useState(false);

  useEffect(() => {
    if (!open || !profileUrl) return;
    let cancelled = false;
    QRCode.toDataURL(profileUrl, {
      width: 260,
      margin: 2,
      errorCorrectionLevel: 'M',
      color: {
        dark: '#111827',
        light: '#ffffff',
      },
    })
      .then((url) => {
        if (!cancelled) setQrDataUrl(url);
      })
      .catch(() => {
        if (!cancelled) setQrDataUrl(null);
      });
    return () => {
      cancelled = true;
    };
  }, [open, profileUrl]);

  useEffect(() => {
    if (!open) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') onClose();
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [open, onClose]);

  if (!open) return null;

  async function handleCopy() {
    try {
      await navigator.clipboard.writeText(profileUrl);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1600);
    } catch {
      // ignore clipboard errors
    }
  }

  function handleDownloadQr() {
    if (!qrDataUrl) return;
    const a = document.createElement('a');
    a.href = qrDataUrl;
    a.download = `pokox-${username.toLowerCase().replace(/[^a-z0-9._-]/g, '_')}-qr.png`;
    a.click();
  }

  async function handleNativeShare() {
    if (typeof navigator === 'undefined' || !navigator.share) return;
    try {
      await navigator.share({
        title: `${username} on PokoX`,
        text: `Check out @${username}'s profile on PokoX`,
        url: profileUrl,
      });
    } catch {
      // user cancelled
    }
  }

  const canNativeShare = typeof navigator !== 'undefined' && typeof navigator.share === 'function';

  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-label={`Share ${username}'s profile`}
      onClick={onClose}
      style={{
        position: 'fixed',
        inset: 0,
        zIndex: 1250,
        display: 'flex',
        alignItems: 'center',
        justifyContent: 'center',
        padding: '1rem',
        background: 'rgba(0, 0, 0, 0.58)',
        backdropFilter: 'blur(4px)',
      }}
    >
      <div
        className="poko-animate-in"
        onClick={(e) => e.stopPropagation()}
        style={{
          width: '100%',
          maxWidth: 380,
          borderRadius: 12,
          background: 'var(--poko-surface-hover)',
          border: '1px solid var(--poko-border)',
          boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
          padding: '1.35rem',
          display: 'flex',
          flexDirection: 'column',
          gap: '1rem',
        }}
      >
        <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
          <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>Share Profile</h2>
          <button type="button" aria-label="Close" onClick={onClose} className="poko-icon-btn">
            ×
          </button>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
          <PokoHeadshot
            size={48}
            headColor={colors?.head}
            torsoColor={colors?.torso}
            armsColor={colors?.arms}
            legsColor={colors?.legs}
            border="1px solid var(--poko-border-muted)"
          />
          <div style={{ minWidth: 0 }}>
            <div style={{ display: 'flex', alignItems: 'center', gap: 4, fontWeight: 700, fontSize: '0.96rem' }}>
              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>{username}</span>
              {badges.map((b) => (
                <UserBadgeIcon key={b} badge={b} size={15} />
              ))}
            </div>
            <div style={{ fontSize: '0.78rem', color: 'var(--poko-text-dim)' }}>@{username}</div>
          </div>
        </div>

        <div
          style={{
            alignSelf: 'center',
            padding: '0.75rem',
            borderRadius: 12,
            background: '#ffffff',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            width: 224,
            height: 224,
          }}
        >
          {qrDataUrl ? (
            <img
              src={qrDataUrl}
              alt={`QR code for ${username}'s profile`}
              width={200}
              height={200}
              style={{ width: 200, height: 200, display: 'block', borderRadius: 4 }}
            />
          ) : (
            <span style={{ fontSize: '0.78rem', color: '#4b5563' }}>Generating QR…</span>
          )}
        </div>

        <div style={{ fontSize: '0.76rem', color: 'var(--poko-text-muted)', textAlign: 'center' }}>
          Scan to open @{username}&apos;s profile on any device.
        </div>

        <div style={{ display: 'flex', gap: '0.45rem', alignItems: 'center' }}>
          <input
            type="text"
            readOnly
            value={profileUrl}
            aria-label="Profile URL"
            onFocus={(e) => e.currentTarget.select()}
            className="poko-input"
            style={{ flex: 1, height: 36, fontSize: '0.78rem', minWidth: 0 }}
          />
          <button
            type="button"
            onClick={handleCopy}
            className="poko-btn poko-btn-blue"
            style={{ height: 36, flexShrink: 0 }}
          >
            {copied ? 'Copied!' : 'Copy'}
          </button>
        </div>

        <div style={{ display: 'flex', gap: '0.5rem' }}>
          <button
            type="button"
            onClick={handleDownloadQr}
            disabled={!qrDataUrl}
            className="poko-btn poko-btn-ghost"
            style={{ flex: 1, height: 34, fontSize: '0.8rem' }}
          >
            Download QR
          </button>
          {canNativeShare && (
            <button
              type="button"
              onClick={handleNativeShare}
              className="poko-btn poko-btn-ghost"
              style={{ flex: 1, height: 34, fontSize: '0.8rem' }}
            >
              Share…
            </button>
          )}
        </div>
      </div>
    </div>
  );
}
