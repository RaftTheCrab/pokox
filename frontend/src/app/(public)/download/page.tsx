'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';

interface ArtifactInfo {
  url: string | null;
  sha256: string | null;
  // D4: base64 minisign-compatible Ed25519 signature over the artifact
  // (PokoX-Win64.zip.minisig's signature line), when the release is signed.
  signature: string | null;
}

interface DownloadsManifest {
  windows: ArtifactInfo;
  android: ArtifactInfo;
  studio: ArtifactInfo;
}

export default function DownloadPage() {
  const [platform, setPlatform] = useState<'windows' | 'android'>('windows');
  const [manifest, setManifest] = useState<DownloadsManifest | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [copiedKey, setCopiedKey] = useState<string | null>(null);

  useEffect(() => {
    fetch('/api/downloads/latest', { cache: 'no-store' })
      .then((r) => r.json() as Promise<DownloadsManifest>)
      .then((data) => setManifest(data))
      .catch(() => {});
  }, []);

  const clientArtifact = platform === 'windows' ? manifest?.windows : manifest?.android;
  const studioArtifact = manifest?.studio;

  function handleDownload(artifact: ArtifactInfo | undefined, label: string) {
    setNotice(null);
    if (artifact?.url) {
      window.location.href = artifact.url;
      return;
    }
    setNotice(`${label} release binary is not hosted here yet. Set POKOX_DOWNLOAD_BASE_URL or build from source.`);
  }

  async function copyHash(key: string, hash: string) {
    try {
      await navigator.clipboard.writeText(hash);
      setCopiedKey(key);
      setTimeout(() => setCopiedKey(null), 1500);
    } catch {
      // ignore
    }
  }

  // D4: the verify command a player runs after downloading — the same
  // minisign flow the release tools document (tools/release/README.md).
  function verifyCommand(artifact: ArtifactInfo | undefined, file: string) {
    if (!artifact?.signature) return null;
    return `minisign -V -p pokox-release.pub -m ${file}`;
  }

  return (
    <main style={{ maxWidth: 940, margin: '2rem auto', padding: '0 1.25rem' }}>
      <div style={{ textAlign: 'center', marginBottom: '1.75rem' }}>
        <h1 style={{ margin: 0, fontSize: '1.75rem', fontWeight: 800 }}>Download PokoX</h1>
        <p style={{ margin: '0.4rem 0 0', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
          Get PokoX and Poko Studio for Windows or Android.
        </p>

        <div
          style={{
            display: 'inline-flex',
            gap: '0.35rem',
            padding: 4,
            marginTop: '1rem',
            background: 'var(--poko-surface)',
            border: '1px solid var(--poko-border)',
            borderRadius: 10,
          }}
        >
          <button
            type="button"
            onClick={() => {
              setPlatform('windows');
              setNotice(null);
            }}
            className="poko-btn"
            style={{
              height: 32,
              background: platform === 'windows' ? 'var(--poko-blue)' : 'transparent',
              color: platform === 'windows' ? '#fff' : 'var(--poko-text-muted)',
            }}
          >
            Windows
          </button>
          <button
            type="button"
            onClick={() => {
              setPlatform('android');
              setNotice(null);
            }}
            className="poko-btn"
            style={{
              height: 32,
              background: platform === 'android' ? 'var(--poko-blue)' : 'transparent',
              color: platform === 'android' ? '#fff' : 'var(--poko-text-muted)',
            }}
          >
            Android
          </button>
        </div>
      </div>

      {notice && (
        <div
          className="poko-card"
          style={{
            padding: '0.75rem 1rem',
            marginBottom: '1.25rem',
            fontSize: '0.8125rem',
            color: 'var(--poko-text-muted)',
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            flexWrap: 'wrap',
            gap: '0.75rem',
          }}
        >
          <span>{notice}</span>
          <Link href="/docs?topic=build" style={{ color: 'var(--poko-blue)', fontWeight: 600 }}>
            Build Guide ›
          </Link>
        </div>
      )}

      <div
        style={{
          display: 'grid',
          gridTemplateColumns: 'repeat(auto-fit, minmax(min(100%, 280px), 1fr))',
          gap: '1.25rem',
        }}
      >
        <section className="poko-card" style={{ padding: '1.5rem', display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
            <img
              src="/images/branding/pokox-logo.svg"
              alt="PokoX"
              width={42}
              height={42}
              style={{ display: 'block' }}
            />
            <div>
              <h2 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800 }}>PokoX</h2>
              <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>
                {platform === 'windows' ? 'Windows 11+' : 'Android 11+'}
              </div>
            </div>
          </div>

          <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.875rem', lineHeight: 1.5 }}>
            Play games with friends or solo offline.
          </p>

          {clientArtifact?.sha256 && (
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.7rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                SHA-256: {clientArtifact.sha256}
              </span>
              <button type="button" onClick={() => copyHash('client', clientArtifact.sha256!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.6875rem' }}>
                {copiedKey === 'client' ? 'Copied' : 'Copy'}
              </button>
            </div>
          )}

          {clientArtifact?.signature && (
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.7rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                Signature: {clientArtifact.signature}
              </span>
              <button type="button" onClick={() => copyHash('client-sig', clientArtifact.signature!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.6875rem' }}>
                {copiedKey === 'client-sig' ? 'Copied' : 'Copy'}
              </button>
            </div>
          )}

          <button
            type="button"
            onClick={() => handleDownload(clientArtifact, `PokoX (${platform})`)}
            className="poko-btn poko-btn-blue"
            style={{ width: '100%', marginTop: 'auto' }}
          >
            {platform === 'windows' ? 'Download for Windows' : 'Download for Android'}
          </button>
        </section>

        <section className="poko-card" style={{ padding: '1.5rem', display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
            <img
              src="/images/branding/poko-studio.jpg"
              alt="Poko Studio"
              width={42}
              height={42}
              style={{ borderRadius: 8, objectFit: 'cover' }}
            />
            <div>
              <h2 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800 }}>Poko Studio</h2>
              <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>
                {platform === 'windows' ? 'Windows 11+' : 'Android 11+'}
              </div>
            </div>
          </div>

          <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.875rem', lineHeight: 1.5 }}>
            Build and publish your own PokoX games.
          </p>

          <ul style={{ margin: 0, paddingLeft: '1.1rem', color: 'var(--poko-text-muted)', fontSize: '0.8125rem', lineHeight: 1.6 }}>
            <li>3D scene &amp; UI editor</li>
            <li>Mute scripting &amp; testing</li>
            <li>One-click publishing</li>
          </ul>

          {studioArtifact?.sha256 && (
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.7rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                SHA-256: {studioArtifact.sha256}
              </span>
              <button type="button" onClick={() => copyHash('studio', studioArtifact.sha256!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.6875rem' }}>
                {copiedKey === 'studio' ? 'Copied' : 'Copy'}
              </button>
            </div>
          )}

          {studioArtifact?.signature && (
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8, fontSize: '0.7rem', fontFamily: 'monospace', color: 'var(--poko-text-dim)' }}>
              <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                Signature: {studioArtifact.signature}
              </span>
              <button type="button" onClick={() => copyHash('studio-sig', studioArtifact.signature!)} className="poko-btn poko-btn-ghost" style={{ height: 22, padding: '0 0.45rem', fontSize: '0.6875rem' }}>
                {copiedKey === 'studio-sig' ? 'Copied' : 'Copy'}
              </button>
            </div>
          )}

          <button
            type="button"
            onClick={() => handleDownload(studioArtifact, 'Poko Studio')}
            className="poko-btn poko-btn-green"
            style={{ width: '100%', marginTop: 'auto' }}
          >
            Download Poko Studio
          </button>
        </section>
      </div>

      {clientArtifact?.signature && (
        <section
          className="poko-card"
          style={{ padding: '1.25rem 1.5rem', marginTop: '1.5rem', display: 'flex', flexDirection: 'column', gap: '0.6rem' }}
        >
          <h3 style={{ margin: 0, fontSize: '0.9375rem', fontWeight: 700 }}>Verify your download</h3>
          <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.8125rem', lineHeight: 1.6 }}>
            Compare the SHA-256 hash above against <code>SHA256SUMS</code> attached to the
            release, then verify the minisign-compatible Ed25519 signature against the
            PokoX release public key (committed in the repo at{' '}
            <code>tools/release/pokox-release.pub</code>):
          </p>
          <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 8 }}>
            <code style={{ fontSize: '0.75rem', color: 'var(--poko-text)' }}>
              {verifyCommand(clientArtifact, platform === 'windows' ? 'PokoX-Win64.zip' : 'app-release.apk')}
            </code>
            <button
              type="button"
              onClick={() => copyHash('client-verify', verifyCommand(clientArtifact, platform === 'windows' ? 'PokoX-Win64.zip' : 'app-release.apk')!)}
              className="poko-btn poko-btn-ghost"
              style={{ height: 22, padding: '0 0.45rem', fontSize: '0.6875rem' }}
            >
              {copiedKey === 'client-verify' ? 'Copied' : 'Copy'}
            </button>
          </div>
          <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.8125rem', lineHeight: 1.6 }}>
            PokoX does not sign its Windows binaries with Authenticode for V1, so Windows
            SmartScreen may show an <em>&quot;Unknown publisher&quot;</em> warning — that is expected.
            The SHA-256 checksums plus the Ed25519 release signature above are the
            verification path; the in-game client additionally verifies every content
            manifest against a built-in release key before loading anything.
          </p>
        </section>
      )}
    </main>
  );
}
