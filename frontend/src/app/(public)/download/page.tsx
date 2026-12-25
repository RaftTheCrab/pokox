'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { MosaicBackdrop } from '@/components/layout/MosaicBackdrop';

interface ArtifactInfo {
  url: string | null;
  sha256: string | null;
  signature: string | null;
}

interface DownloadsManifest {
  windows: ArtifactInfo;
  android: ArtifactInfo;
  studio: ArtifactInfo;
}

type DownloadTarget = {
  id: 'client' | 'studio';
  name: string;
  platformLabel: string;
  icon: string;
  artifact: ArtifactInfo | undefined;
};

export default function DownloadPage() {
  const [platform, setPlatform] = useState<'windows' | 'android'>('windows');
  const [manifest, setManifest] = useState<DownloadsManifest | null>(null);
  const [activeDownload, setActiveDownload] = useState<DownloadTarget | null>(null);
  const [copiedKey, setCopiedKey] = useState<string | null>(null);

  useEffect(() => {
    fetch('/api/downloads/latest', { cache: 'no-store' })
      .then((r) => r.json() as Promise<DownloadsManifest>)
      .then((data) => setManifest(data))
      .catch(() => { });
  }, []);

  const clientArtifact = platform === 'windows' ? manifest?.windows : manifest?.android;
  const studioArtifact = manifest?.studio;
  const isWindows = platform === 'windows';

  function triggerDownload(target: DownloadTarget) {
    setActiveDownload(target);
    if (target.artifact?.url) {
      window.location.href = target.artifact.url;
    }
  }

  async function copyText(key: string, value: string) {
    try {
      await navigator.clipboard.writeText(value);
      setCopiedKey(key);
      setTimeout(() => setCopiedKey(null), 1600);
    } catch {
      // ignore
    }
  }

  const verifyCmd = activeDownload?.artifact?.signature
    ? `minisign -V -p pokox-release.pub -m ${activeDownload.id === 'studio'
      ? 'PokoStudio-Win64.zip'
      : isWindows
        ? 'PokoX-Win64.zip'
        : 'app-release.apk'
    }`
    : null;

  const installSteps = isWindows
    ? [
      { title: 'Open the download', desc: 'Find the file in your Downloads folder and extract or launch it.' },
      { title: 'Pass Windows SmartScreen', desc: 'Because early builds are not yet code-signed, click "More info" then "Run anyway".' },
      { title: 'Finish setup', desc: 'Follow the prompt, then return to PokoX and press Play on any game.' },
    ]
    : [
      { title: 'Open the APK file', desc: 'Tap the downloaded app-release.apk from your browser or Files app.' },
      { title: 'Allow unknown apps', desc: 'If prompted, enable "Allow from this source" for your browser in Android settings.' },
      { title: 'Install and launch', desc: 'Tap "Install", then open PokoX from your home screen.' },
    ];

  return (
    <div className="poko-download-wrap">
      <MosaicBackdrop />

      <div
        className="poko-animate-in"
        style={{
          position: 'relative',
          zIndex: 1,
          width: '100%',
          maxWidth: activeDownload ? 620 : 780,
          display: 'flex',
          flexDirection: 'column',
          gap: '1.35rem',
        }}
      >
        {activeDownload ? (
          <section
            key={activeDownload.id}
            className="poko-animate-in"
            style={{
              padding: '2rem',
              borderRadius: 12,
              background: 'color-mix(in srgb, var(--poko-surface) 92%, transparent)',
              backdropFilter: 'blur(14px)',
              border: '1px solid var(--poko-border)',
              display: 'flex',
              flexDirection: 'column',
              gap: '1.35rem',
            }}
          >
            <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', textAlign: 'center', gap: '0.65rem' }}>
              <img
                src={activeDownload.icon}
                alt={activeDownload.name}
                width={56}
                height={56}
                style={{
                  borderRadius: 8,
                  objectFit: 'cover',
                  border: '1px solid var(--poko-border)',
                  display: 'block',
                }}
              />
              <h1 style={{ margin: 0, fontSize: '1.4rem', fontWeight: 800 }}>
                {activeDownload.artifact?.url
                  ? `Thanks for downloading ${activeDownload.name}`
                  : `${activeDownload.name} (${activeDownload.platformLabel})`}
              </h1>

              {activeDownload.artifact?.url ? (
                <p style={{ margin: 0, fontSize: '0.86rem', color: 'var(--poko-text-muted)' }}>
                  Your download should start automatically.{' '}
                  <button
                    type="button"
                    onClick={() => triggerDownload(activeDownload)}
                    style={{
                      background: 'transparent',
                      border: 0,
                      padding: 0,
                      color: 'var(--poko-blue)',
                      fontSize: '0.86rem',
                      fontWeight: 600,
                      textDecoration: 'underline',
                      cursor: 'pointer',
                    }}
                  >
                    Click here to retry
                  </button>
                  .
                </p>
              ) : (
                <p style={{ margin: 0, fontSize: '0.86rem', color: 'var(--poko-text-muted)', maxWidth: 460 }}>
                  This build isn&apos;t hosted here yet. Once you have the file or build it from source, follow the steps below to install.
                </p>
              )}
            </div>

            <div
              style={{
                borderTop: '1px solid var(--poko-border-muted)',
                paddingTop: '1.25rem',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.85rem',
              }}
            >
              <div style={{ fontSize: '0.86rem', fontWeight: 700 }}>
                How to install ({activeDownload.platformLabel})
              </div>
              {installSteps.map((step, i) => (
                <div key={step.title} style={{ display: 'flex', alignItems: 'flex-start', gap: '0.75rem' }}>
                  <span
                    aria-hidden="true"
                    style={{
                      width: 24,
                      height: 24,
                      borderRadius: '50%',
                      background: 'var(--poko-btn-secondary)',
                      color: 'var(--poko-text)',
                      fontSize: '0.74rem',
                      fontWeight: 700,
                      display: 'inline-flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      flexShrink: 0,
                      marginTop: 1,
                    }}
                  >
                    {i + 1}
                  </span>
                  <div>
                    <div style={{ fontSize: '0.85rem', fontWeight: 650 }}>{step.title}</div>
                    <div style={{ fontSize: '0.79rem', color: 'var(--poko-text-muted)', marginTop: 2, lineHeight: 1.45 }}>
                      {step.desc}
                    </div>
                  </div>
                </div>
              ))}
            </div>

            {verifyCmd && (
              <div
                style={{
                  padding: '0.75rem 0.9rem',
                  borderRadius: 10,
                  background: 'var(--poko-bg)',
                  border: '1px solid var(--poko-border-muted)',
                  display: 'flex',
                  alignItems: 'center',
                  justifyContent: 'space-between',
                  gap: 8,
                  flexWrap: 'wrap',
                }}
              >
                <code style={{ fontSize: '0.74rem', color: 'var(--poko-text-muted)', wordBreak: 'break-all' }}>
                  {verifyCmd}
                </code>
                <button
                  type="button"
                  onClick={() => copyText('verify', verifyCmd)}
                  className="poko-btn poko-btn-ghost"
                  style={{ height: 26, padding: '0 0.6rem', fontSize: '0.72rem' }}
                >
                  {copiedKey === 'verify' ? 'Copied' : 'Copy'}
                </button>
              </div>
            )}

            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: '0.65rem', paddingTop: '0.25rem' }}>
              <button
                type="button"
                onClick={() => setActiveDownload(null)}
                className="poko-btn poko-btn-ghost"
                style={{ height: 34 }}
              >
                ← Back to downloads
              </button>
              <Link href="/docs?topic=build" className="poko-btn poko-btn-outline" style={{ height: 34 }}>
                Build guide
              </Link>
            </div>
          </section>
        ) : (
          <>
            {/* Hero */}
            <div style={{ textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.65rem' }}>
              <div style={{ display: 'inline-flex', alignItems: 'center', gap: '0.1rem', marginBottom: 4, color: 'var(--poko-text)' }}>
                <img src="/images/branding/pokox-logo.svg" alt="" width={34} height={34} style={{ display: 'block', marginTop: -2 }} />
                <span style={{ fontSize: '2.1rem', fontWeight: 900, letterSpacing: '0.02em', lineHeight: 1 }}>OKOX</span>
              </div>

              <h1 style={{ margin: 0, fontSize: '1.35rem', fontWeight: 700, letterSpacing: '-0.01em' }}>
                Download for {isWindows ? 'Windows' : 'Android'}
              </h1>

              <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.88rem', maxWidth: 460 }}>
                Play experiences online or offline, or build your own in Poko Studio.
              </p>

              {/* Segmented Platform Switcher */}
              <div
                role="tablist"
                aria-label="Platform"
                style={{
                  display: 'inline-flex',
                  gap: 3,
                  padding: 4,
                  marginTop: 6,
                  background: 'color-mix(in srgb, var(--poko-surface) 88%, transparent)',
                  backdropFilter: 'blur(8px)',
                  border: '1px solid var(--poko-border)',
                  borderRadius: 10,
                }}
              >
                {([
                  ['windows', 'Windows'],
                  ['android', 'Android'],
                ] as const).map(([id, label]) => {
                  const active = platform === id;
                  return (
                    <button
                      key={id}
                      type="button"
                      role="tab"
                      aria-selected={active}
                      onClick={() => setPlatform(id)}
                      style={{
                        height: 32,
                        padding: '0 1rem',
                        borderRadius: 7,
                        border: 0,
                        background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                        color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                        fontSize: '0.82rem',
                        fontWeight: 650,
                        cursor: 'pointer',
                        transition: 'background-color 130ms ease, color 130ms ease',
                      }}
                    >
                      {label}
                    </button>
                  );
                })}
              </div>
            </div>

            {/* Download Cards */}
            <div
              style={{
                display: 'grid',
                gridTemplateColumns: 'repeat(auto-fit, minmax(min(100%, 280px), 1fr))',
                gap: '1rem',
              }}
            >
              {/* PokoX Client */}
              <section
                style={{
                  padding: '1.5rem',
                  borderRadius: 12,
                  background: 'color-mix(in srgb, var(--poko-surface) 90%, transparent)',
                  backdropFilter: 'blur(12px)',
                  border: '1px solid var(--poko-border)',
                  display: 'flex',
                  flexDirection: 'column',
                  gap: '1rem',
                }}
              >
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.85rem' }}>
                  <img
                    src="/images/branding/pokox-logo.jpg"
                    alt="PokoX"
                    width={46}
                    height={46}
                    style={{
                      display: 'block',
                      borderRadius: 11,
                      objectFit: 'cover',
                      border: '1px solid var(--poko-border)',
                      flexShrink: 0,
                    }}
                  />
                  <div>
                    <h2 style={{ margin: 0, fontSize: '1.1rem', fontWeight: 700 }}>PokoX</h2>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>
                      {isWindows ? 'Windows 11+ · 64-bit' : 'Android 11+ · APK'}
                    </div>
                  </div>
                </div>

                <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.85rem', lineHeight: 1.5 }}>
                  Launch and play games with friends or solo offline.
                </p>

                {clientArtifact?.sha256 && (
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.72rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
                    <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      SHA-256: {clientArtifact.sha256}
                    </span>
                    <button type="button" onClick={() => copyText('client', clientArtifact.sha256!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.68rem' }}>
                      {copiedKey === 'client' ? 'Copied' : 'Copy'}
                    </button>
                  </div>
                )}

                <button
                  type="button"
                  onClick={() =>
                    triggerDownload({
                      id: 'client',
                      name: 'PokoX',
                      platformLabel: isWindows ? 'Windows' : 'Android',
                      icon: '/images/branding/pokox-logo.jpg',
                      artifact: clientArtifact,
                    })
                  }
                  className="poko-btn poko-btn-blue"
                  style={{ width: '100%', height: 42, borderRadius: 10, marginTop: 'auto', fontSize: '0.88rem' }}
                >
                  {clientArtifact?.url
                    ? isWindows ? 'Download for Windows' : 'Download for Android'
                    : 'View Install Guide'}
                </button>
              </section>

              {/* Poko Studio */}
              <section
                style={{
                  padding: '1.5rem',
                  borderRadius: 12,
                  background: 'color-mix(in srgb, var(--poko-surface) 90%, transparent)',
                  backdropFilter: 'blur(12px)',
                  border: '1px solid var(--poko-border)',
                  display: 'flex',
                  flexDirection: 'column',
                  gap: '1rem',
                }}
              >
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.85rem' }}>
                  <img
                    src="/images/branding/poko-studio.jpg"
                    alt="Poko Studio"
                    width={46}
                    height={46}
                    style={{
                      display: 'block',
                      borderRadius: 11,
                      objectFit: 'cover',
                      border: '1px solid var(--poko-border)',
                      flexShrink: 0,
                    }}
                  />
                  <div>
                    <h2 style={{ margin: 0, fontSize: '1.1rem', fontWeight: 700 }}>Poko Studio</h2>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>
                      {isWindows ? 'Windows 11+ · 64-bit' : 'Android 11+'}
                    </div>
                  </div>
                </div>

                <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.85rem', lineHeight: 1.5 }}>
                  Build 3D scenes, script with Mute, and publish .pkx bundles.
                </p>

                {studioArtifact?.sha256 && (
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.72rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
                    <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      SHA-256: {studioArtifact.sha256}
                    </span>
                    <button type="button" onClick={() => copyText('studio', studioArtifact.sha256!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.68rem' }}>
                      {copiedKey === 'studio' ? 'Copied' : 'Copy'}
                    </button>
                  </div>
                )}

                <button
                  type="button"
                  onClick={() =>
                    triggerDownload({
                      id: 'studio',
                      name: 'Poko Studio',
                      platformLabel: isWindows ? 'Windows' : 'Android',
                      icon: '/images/branding/poko-studio.jpg',
                      artifact: studioArtifact,
                    })
                  }
                  className="poko-btn poko-btn-ghost"
                  style={{ width: '100%', height: 42, borderRadius: 10, marginTop: 'auto', fontSize: '0.88rem' }}
                >
                  {studioArtifact?.url ? 'Download Poko Studio' : 'View Install Guide'}
                </button>
              </section>
            </div>

            {/* System Requirements */}
            <section
              aria-label="System requirements"
              style={{
                borderRadius: 12,
                background: 'color-mix(in srgb, var(--poko-surface) 90%, transparent)',
                backdropFilter: 'blur(12px)',
                border: '1px solid var(--poko-border)',
                padding: '1.1rem 1.35rem',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.7rem',
              }}
            >
              <div style={{ fontSize: '0.84rem', fontWeight: 700 }}>
                {isWindows ? 'Windows System Requirements' : 'Android System Requirements'}
              </div>
              <div
                style={{
                  display: 'grid',
                  gridTemplateColumns: 'repeat(auto-fit, minmax(150px, 1fr))',
                  gap: '0.65rem',
                  fontSize: '0.78rem',
                }}
              >
                {(isWindows
                  ? [
                      ['OS', 'Windows 11 (64-bit)'],
                      ['Memory', '8 GB RAM min'],
                      ['Graphics', 'DirectX 12 / Vulkan'],
                      ['Storage', '1 GB free space'],
                    ]
                  : [
                      ['OS', 'Android 11 or newer'],
                      ['Memory', '4 GB RAM min'],
                      ['Graphics', 'Vulkan 1.1+ GPU'],
                      ['Storage', '500 MB free space'],
                    ]
                ).map(([label, val]) => (
                  <div key={label} style={{ display: 'flex', flexDirection: 'column', gap: 2 }}>
                    <span style={{ color: 'var(--poko-text-dim)', fontWeight: 600 }}>{label}</span>
                    <span style={{ color: 'var(--poko-text-muted)' }}>{val}</span>
                  </div>
                ))}
              </div>
            </section>

            <div style={{ textAlign: 'center', fontSize: '0.78rem', color: 'var(--poko-text-muted)' }}>
              <Link href="/docs?topic=build" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>
                Build from source
              </Link>
              <span style={{ margin: '0 0.5rem', opacity: 0.5 }}>·</span>
              <Link href="/status" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>
                System status
              </Link>
            </div>
          </>
        )}
      </div>
    </div>
  );
}
