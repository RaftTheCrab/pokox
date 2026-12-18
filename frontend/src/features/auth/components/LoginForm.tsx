'use client';

// OD-8 D2: sign-in runs through Firebase Auth. This component authenticates
// with Firebase (email/password, or Google when the provider is enabled in
// the project), obtains the ID token, and posts it to /api/auth/session —
// the server verifies it fully (signature, expiry, audience, issuer) before
// issuing the portal session cookie. The browser never picks its identity:
// the server derives the username from the VERIFIED token's email.
import { useRouter } from 'next/navigation';
import { useState } from 'react';
import {
  createUserWithEmailAndPassword,
  getIdToken,
  GoogleAuthProvider,
  signInWithEmailAndPassword,
  signInWithPopup,
} from 'firebase/auth';
import { FirebaseConfigError, getFirebaseAuth } from '@/lib/auth/firebase-client';

function firebaseErrorMessage(errorCode: string): string {
  switch (errorCode) {
    case 'auth/invalid-credential':
    case 'auth/wrong-password':
    case 'auth/user-not-found':
      return 'Incorrect email or password.';
    case 'auth/email-already-in-use':
      return 'That email already has an account — log in instead.';
    case 'auth/weak-password':
      return 'Password must be at least 6 characters.';
    case 'auth/invalid-email':
      return 'Enter a valid email address.';
    case 'auth/too-many-requests':
      return 'Too many attempts — wait a moment and try again.';
    case 'auth/operation-not-allowed':
    case 'auth/configuration-not-found':
      return 'This sign-in method is not enabled yet for PokoX.';
    case 'auth/popup-closed-by-user':
    case 'auth/cancelled-popup-request':
      return 'Google sign-in was cancelled.';
    case 'auth/network-request-failed':
      return 'Network error reaching the sign-in service.';
    default:
      return 'Sign-in failed. Please try again.';
  }
}

export function LoginForm() {
  const router = useRouter();
  const [mode, setMode] = useState<'login' | 'signup'>('login');
  const [showPassword, setShowPassword] = useState(false);
  const [email, setEmail] = useState('');
  const [password, setPassword] = useState('');
  const [ageConfirmed, setAgeConfirmed] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);

  /** Firebase sign-in, then the verified-token exchange for the session cookie. */
  async function submitAuth(e: React.FormEvent) {
    e.preventDefault();
    setError(null);

    const trimmed = email.trim();
    if (trimmed.length === 0 || !trimmed.includes('@')) {
      setError('Enter a valid email address.');
      return;
    }
    if (password.length < 6) {
      setError('Password must be at least 6 characters.');
      return;
    }
    if (mode === 'signup' && !ageConfirmed) {
      setError('Please confirm you are at least 13 years old.');
      return;
    }

    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      if (mode === 'signup') {
        await createUserWithEmailAndPassword(auth, trimmed, password);
      } else {
        await signInWithEmailAndPassword(auth, trimmed, password);
      }
      const idToken = await getIdToken(auth.currentUser!);

      const res = await fetch('/api/auth/session', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ idToken }),
      });
      const data = (await res.json()) as { error?: string };
      if (!res.ok) {
        setError(data.error ?? 'Authentication failed.');
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/home');
      router.refresh();
    } catch (err) {
      if (err instanceof FirebaseConfigError) {
        setError(err.message);
        return;
      }
      const code = typeof err === 'object' && err !== null && 'code' in err ? String((err as { code: unknown }).code) : '';
      setError(code.startsWith('auth/') ? firebaseErrorMessage(code) : 'Sign-in failed. Please try again.');
    } finally {
      setSubmitting(false);
    }
  }

  async function signInWithGoogle() {
    setError(null);
    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      const provider = new GoogleAuthProvider();
      await signInWithPopup(auth, provider);
      const idToken = await getIdToken(auth.currentUser!);
      const res = await fetch('/api/auth/session', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ idToken }),
      });
      const data = (await res.json()) as { error?: string };
      if (!res.ok) {
        setError(data.error ?? 'Authentication failed.');
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/home');
      router.refresh();
    } catch (err) {
      if (err instanceof FirebaseConfigError) {
        setError(err.message);
        return;
      }
      const code = typeof err === 'object' && err !== null && 'code' in err ? String((err as { code: unknown }).code) : '';
      setError(code.startsWith('auth/') ? firebaseErrorMessage(code) : 'Google sign-in failed. Please try again.');
    } finally {
      setSubmitting(false);
    }
  }

  return (
    <section
      className="poko-card"
      style={{
        width: '100%',
        padding: '1.5rem',
        border: '1px solid rgba(255, 255, 255, 0.08)',
        boxShadow: '0 20px 50px rgba(0, 0, 0, 0.45)',
      }}
    >
      <div
        style={{
          display: 'grid',
          gridTemplateColumns: '1fr 1fr',
          background: 'rgba(0, 0, 0, 0.25)',
          borderRadius: 8,
          border: '1px solid rgba(255, 255, 255, 0.06)',
          padding: 3,
          marginBottom: '1.25rem',
        }}
      >
        <button
          type="button"
          onClick={() => {
            setMode('login');
            setError(null);
          }}
          style={{
            height: 32,
            border: 'none',
            borderRadius: 6,
            fontSize: '0.8125rem',
            fontWeight: 600,
            cursor: 'pointer',
            background: mode === 'login' ? 'rgba(255, 255, 255, 0.1)' : 'transparent',
            color: mode === 'login' ? '#ffffff' : 'var(--poko-text-muted)',
            boxShadow: mode === 'login' ? '0 1px 2px rgba(0, 0, 0, 0.25)' : 'none',
          }}
        >
          Log In
        </button>
        <button
          type="button"
          onClick={() => {
            setMode('signup');
            setError(null);
          }}
          style={{
            height: 32,
            border: 'none',
            borderRadius: 6,
            fontSize: '0.8125rem',
            fontWeight: 600,
            cursor: 'pointer',
            background: mode === 'signup' ? 'rgba(255, 255, 255, 0.1)' : 'transparent',
            color: mode === 'signup' ? '#ffffff' : 'var(--poko-text-muted)',
            boxShadow: mode === 'signup' ? '0 1px 2px rgba(0, 0, 0, 0.25)' : 'none',
          }}
        >
          Sign Up
        </button>
      </div>

      <form onSubmit={submitAuth} noValidate style={{ display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
        <label style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
          <span style={{ fontSize: '0.6875rem', fontWeight: 700, letterSpacing: '0.05em', color: 'var(--poko-text-muted)' }}>
            EMAIL
          </span>
          <input
            type="email"
            className="poko-input"
            value={email}
            onChange={(e) => setEmail(e.target.value)}
            placeholder="Enter email"
            autoComplete="email"
            style={{
              height: 38,
              padding: '0 0.8rem',
              borderRadius: 7,
              border: '1px solid var(--poko-border)',
              background: 'var(--poko-surface-elevated)',
              color: 'var(--poko-text)',
              fontSize: '0.875rem',
            }}
          />
        </label>

        <label style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
          <span style={{ fontSize: '0.6875rem', fontWeight: 700, letterSpacing: '0.05em', color: 'var(--poko-text-muted)' }}>
            PASSWORD
          </span>
          <div style={{ position: 'relative', display: 'flex' }}>
            <input
              type={showPassword ? 'text' : 'password'}
              className="poko-input"
              value={password}
              onChange={(e) => setPassword(e.target.value)}
              placeholder='Enter password'
              autoComplete={mode === 'login' ? 'current-password' : 'new-password'}
              style={{
                width: '100%',
                height: 38,
                padding: '0 3.25rem 0 0.8rem',
                borderRadius: 7,
                border: '1px solid var(--poko-border)',
                background: 'var(--poko-surface-elevated)',
                color: 'var(--poko-text)',
                fontSize: '0.875rem',
              }}
            />
            <button
              type="button"
              onClick={() => setShowPassword((prev) => !prev)}
              aria-label={showPassword ? 'Hide password' : 'Show password'}
              style={{
                position: 'absolute',
                right: 10,
                top: '50%',
                transform: 'translateY(-50%)',
                background: 'none',
                border: 'none',
                color: 'var(--poko-text-muted)',
                cursor: 'pointer',
                fontSize: '0.75rem',
              }}
            >
              {showPassword ? 'Hide' : 'Show'}
            </button>
          </div>
        </label>

        {mode === 'signup' && (
          <label style={{ display: 'flex', alignItems: 'center', gap: '0.55rem', fontSize: '0.75rem', color: 'var(--poko-text-muted)', cursor: 'pointer' }}>
            <input
              type="checkbox"
              checked={ageConfirmed}
              onChange={(e) => setAgeConfirmed(e.target.checked)}
            />
            <span>I confirm I am at least 13 years old.</span>
          </label>
        )}

        {error && (
          <div
            role="alert"
            style={{
              padding: '0.55rem 0.75rem',
              borderRadius: 7,
              background: 'rgba(239, 68, 68, 0.12)',
              border: '1px solid rgba(239, 68, 68, 0.35)',
              color: '#fca5a5',
              fontSize: '0.75rem',
            }}
          >
            {error}
          </div>
        )}

        <button
          type="submit"
          disabled={submitting}
          className="poko-btn poko-btn-green"
          style={{ width: '100%', height: 40, marginTop: '0.2rem' }}
        >
          {submitting ? 'Signing in...' : mode === 'login' ? 'Log In' : 'Create Account'}
        </button>
      </form>

      <div
        style={{
          display: 'flex',
          alignItems: 'center',
          gap: '0.75rem',
          margin: '1rem 0',
          color: 'var(--poko-text-dim)',
          fontSize: '0.75rem',
        }}
      >
        <span style={{ flex: 1, height: 1, background: 'var(--poko-border)' }} />
        <span>OR</span>
        <span style={{ flex: 1, height: 1, background: 'var(--poko-border)' }} />
      </div>

      <button
        type="button"
        disabled={submitting}
        onClick={signInWithGoogle}
        className="poko-btn poko-btn-ghost"
        style={{ width: '100%', height: 38 }}
      >
        <svg width="16" height="16" viewBox="0 0 24 24" aria-hidden="true">
          <path fill="#4285F4" d="M23.745 12.27c0-.7-.06-1.4-.19-2.07H12v4.51h6.6c-.29 1.52-1.14 2.82-2.4 3.68v3.05h3.88c2.27-2.09 3.665-5.17 3.665-9.17Z" />
          <path fill="#34A853" d="M12 24c3.24 0 5.95-1.08 7.93-2.91l-3.88-3.05c-1.08.72-2.45 1.16-4.05 1.16-3.12 0-5.77-2.11-6.72-4.96H1.29v3.14C3.26 21.3 7.31 24 12 24Z" />
          <path fill="#FBBC05" d="M5.28 14.24c-.24-.72-.38-1.49-.38-2.24s.14-1.52.38-2.24V6.62H1.29C.47 8.24 0 10.06 0 12s.47 3.76 1.29 5.38l3.99-3.14Z" />
          <path fill="#EA4335" d="M12 4.75c1.77 0 3.35.61 4.6 1.8l3.42-3.42C17.95 1.19 15.24 0 12 0 7.31 0 3.26 2.7 1.29 6.62l3.99 3.14c.95-2.85 3.6-4.96 6.72-4.96Z" />
        </svg>
        <span>Continue with Google</span>
      </button>
    </section>
  );
}
