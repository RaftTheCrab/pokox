'use client';

import { useRouter } from 'next/navigation';
import { useState } from 'react';
import {
  createUserWithEmailAndPassword,
  getIdToken,
  GoogleAuthProvider,
  sendPasswordResetEmail,
  signInWithEmailAndPassword,
  signInWithPopup,
  updateProfile,
} from 'firebase/auth';
import { FirebaseConfigError, getFirebaseAuth } from '@/lib/auth/firebase-client';
import { HCaptchaWidget } from '@/components/auth/HCaptchaWidget';

function firebaseErrorMessage(errorCode: string): string {
  switch (errorCode) {
    case 'auth/invalid-credential':
    case 'auth/wrong-password':
    case 'auth/user-not-found':
      return 'Incorrect email or password.';
    case 'auth/email-already-in-use':
      return 'That email already has an account. Log in instead.';
    case 'auth/weak-password':
      return 'Password must be at least 6 characters.';
    case 'auth/invalid-email':
      return 'Enter a valid email address.';
    case 'auth/too-many-requests':
      return 'Too many attempts. Wait a moment and try again.';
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

const USERNAME_RE = /^[a-zA-Z0-9_]{3,20}$/;

export function LoginForm() {
  const router = useRouter();
  const hasCaptcha = Boolean(process.env.NEXT_PUBLIC_HCAPTCHA_SITE_KEY?.trim());
  const [mode, setMode] = useState<'login' | 'signup' | 'onboarding' | 'forgot'>('login');
  const [showPassword, setShowPassword] = useState(false);
  const [username, setUsername] = useState('');
  const [displayName, setDisplayName] = useState('');
  const [email, setEmail] = useState('');
  const [password, setPassword] = useState('');
  const [ageConfirmed, setAgeConfirmed] = useState(false);
  const [pendingGoogleToken, setPendingGoogleToken] = useState('');
  const [captchaToken, setCaptchaToken] = useState('');
  const [captchaReset, setCaptchaReset] = useState(0);
  const [error, setError] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [resetSent, setResetSent] = useState(false);
  const [submitting, setSubmitting] = useState(false);

  async function submitPasswordReset(e: React.FormEvent) {
    e.preventDefault();
    setError(null);
    setNotice(null);
    const trimmedEmail = email.trim();
    if (!trimmedEmail || !trimmedEmail.includes('@')) {
      setError('Enter a valid email address.');
      return;
    }
    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      await sendPasswordResetEmail(auth, trimmedEmail);
      setResetSent(true);
      setNotice(`If an account exists for ${trimmedEmail}, we sent a password reset link.`);
    } catch (err) {
      if (err instanceof FirebaseConfigError) {
        setError(err.message);
      } else {
        const code = typeof err === 'object' && err !== null && 'code' in err ? String((err as { code: unknown }).code) : '';
        // Don't leak whether an email is registered on user-not-found.
        if (code === 'auth/user-not-found') {
          setResetSent(true);
          setNotice(`If an account exists for ${trimmedEmail}, we sent a password reset link.`);
        } else {
          setError(code.startsWith('auth/') ? firebaseErrorMessage(code) : 'Could not send reset email.');
        }
      }
    } finally {
      setSubmitting(false);
    }
  }

  async function submitAuth(e: React.FormEvent) {
    e.preventDefault();
    setError(null);

    const trimmedEmail = email.trim();
    const trimmedUser = username.trim();
    const trimmedDisplay = displayName.trim();

    if (mode === 'signup') {
      if (!USERNAME_RE.test(trimmedUser)) {
        setError('Username must be 3-20 characters (letters, numbers, or underscores).');
        return;
      }
      if (trimmedDisplay.length > 32) {
        setError('Display name must be 32 characters or fewer.');
        return;
      }
    }
    if (trimmedEmail.length === 0 || !trimmedEmail.includes('@')) {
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
    if (hasCaptcha && !captchaToken) {
      setError('Please complete the verification check.');
      return;
    }

    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      if (mode === 'signup') {
        const cred = await createUserWithEmailAndPassword(auth, trimmedEmail, password);
        await updateProfile(cred.user, {
          displayName: trimmedDisplay || trimmedUser,
        });
      } else {
        await signInWithEmailAndPassword(auth, trimmedEmail, password);
      }
      const idToken = await getIdToken(auth.currentUser!);

      const res = await fetch('/api/auth/session', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          idToken,
          captchaToken: captchaToken || undefined,
          username: mode === 'signup' ? trimmedUser : undefined,
          displayName: mode === 'signup' ? (trimmedDisplay || trimmedUser) : undefined,
        }),
      });
      const data = (await res.json()) as { error?: string };
      if (!res.ok) {
        setError(data.error ?? 'Authentication failed.');
        setCaptchaToken('');
        setCaptchaReset((v) => v + 1);
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/home');
      router.refresh();
    } catch (err) {
      setCaptchaToken('');
      setCaptchaReset((v) => v + 1);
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
    if (hasCaptcha && !captchaToken) {
      setError('Please complete the verification check first.');
      return;
    }
    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      const provider = new GoogleAuthProvider();
      await signInWithPopup(auth, provider);
      const idToken = await getIdToken(auth.currentUser!);
      const res = await fetch('/api/auth/session', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          idToken,
          captchaToken: captchaToken || undefined,
          requireOnboarding: true,
        }),
      });
      const data = (await res.json()) as { error?: string; needsOnboarding?: boolean; email?: string };
      if (!res.ok) {
        setError(data.error ?? 'Authentication failed.');
        setCaptchaToken('');
        setCaptchaReset((v) => v + 1);
        return;
      }
      if (data.needsOnboarding) {
        setPendingGoogleToken(idToken);
        setDisplayName(auth.currentUser?.displayName ?? '');
        setEmail(data.email ?? auth.currentUser?.email ?? '');
        setAgeConfirmed(false);
        setCaptchaToken('');
        setCaptchaReset((v) => v + 1);
        setMode('onboarding');
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/home');
      router.refresh();
    } catch (err) {
      setCaptchaToken('');
      setCaptchaReset((v) => v + 1);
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

  async function submitOnboarding(e: React.FormEvent) {
    e.preventDefault();
    setError(null);
    const trimmedUser = username.trim();
    const trimmedDisplay = displayName.trim();
    if (!USERNAME_RE.test(trimmedUser)) {
      setError('Username must be 3-20 characters (letters, numbers, or underscores).');
      return;
    }
    if (trimmedDisplay.length > 32) {
      setError('Display name must be 32 characters or fewer.');
      return;
    }
    if (!ageConfirmed) {
      setError('Please confirm you are at least 13 years old.');
      return;
    }
    if (hasCaptcha && !captchaToken) {
      setError('Please complete the verification check.');
      return;
    }
    setSubmitting(true);
    try {
      const auth = getFirebaseAuth();
      if (auth.currentUser) {
        await updateProfile(auth.currentUser, { displayName: trimmedDisplay || trimmedUser });
      }
      const freshToken = auth.currentUser ? await getIdToken(auth.currentUser, true) : pendingGoogleToken;
      const res = await fetch('/api/auth/session', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          idToken: freshToken,
          captchaToken: captchaToken || undefined,
          username: trimmedUser,
          displayName: trimmedDisplay || trimmedUser,
        }),
      });
      const data = (await res.json()) as { error?: string };
      if (!res.ok) {
        setError(data.error ?? 'Could not finish setup.');
        setCaptchaToken('');
        setCaptchaReset((v) => v + 1);
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/home');
      router.refresh();
    } catch {
      setCaptchaToken('');
      setCaptchaReset((v) => v + 1);
      setError('Could not finish account setup. Please try again.');
    } finally {
      setSubmitting(false);
    }
  }

  const labelStyle = {
    fontSize: '0.6875rem',
    fontWeight: 700,
    letterSpacing: '0.05em',
    color: 'var(--poko-text-muted)',
  } as const;

  const inputStyle = {
    height: 38,
    padding: '0 0.8rem',
    borderRadius: 7,
    border: '1px solid var(--poko-border)',
    background: 'var(--poko-surface-elevated)',
    color: 'var(--poko-text)',
    fontSize: '0.875rem',
  } as const;

  if (mode === 'forgot') {
    return (
      <section
        className="poko-card poko-animate-in"
        style={{
          width: '100%',
          padding: '1.6rem',
          borderRadius: 16,
          background: 'color-mix(in srgb, var(--poko-surface) 92%, transparent)',
          backdropFilter: 'blur(12px)',
          border: '1px solid var(--poko-border)',
          boxShadow: '0 24px 56px rgba(0, 0, 0, 0.5)',
          boxSizing: 'border-box',
        }}
      >
        <h2 style={{ margin: '0 0 0.35rem', fontSize: '1.1rem', fontWeight: 700 }}>
          Reset your password
        </h2>
        <p style={{ margin: '0 0 1.15rem', fontSize: '0.8125rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>
          Enter the email linked to your PokoX account and we&apos;ll send you a reset link.
        </p>

        <form onSubmit={submitPasswordReset} noValidate style={{ display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
          <label htmlFor="reset-email" style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
            <span style={labelStyle}>EMAIL</span>
            <input
              id="reset-email"
              name="email"
              type="email"
              autoFocus
              required
              className="poko-input"
              value={email}
              onChange={(e) => setEmail(e.target.value)}
              placeholder="you@example.com"
              autoComplete="email"
              style={{ ...inputStyle, width: '100%', boxSizing: 'border-box' }}
            />
          </label>

          {notice && (
            <div
              role="status"
              style={{
                padding: '0.65rem 0.8rem',
                borderRadius: 7,
                background: 'rgba(16, 185, 129, 0.12)',
                border: '1px solid rgba(16, 185, 129, 0.35)',
                color: 'var(--poko-green)',
                fontSize: '0.78rem',
                lineHeight: 1.4,
              }}
            >
              {notice} Check your spam folder if you don&apos;t see it within a minute.
            </div>
          )}

          {error && (
            <div
              role="alert"
              style={{
                padding: '0.55rem 0.75rem',
                borderRadius: 7,
                background: 'rgba(239, 68, 68, 0.12)',
                border: '1px solid rgba(239, 68, 68, 0.35)',
                color: 'var(--poko-danger)',
                fontSize: '0.78rem',
              }}
            >
              {error}
            </div>
          )}

          <button type="submit" disabled={submitting} className="poko-btn poko-btn-blue" style={{ width: '100%', height: 40 }}>
            {submitting ? 'Sending...' : resetSent ? 'Send Another Link' : 'Send Reset Link'}
          </button>

          <button
            type="button"
            disabled={submitting}
            onClick={() => {
              setError(null);
              setNotice(null);
              setResetSent(false);
              setMode('login');
            }}
            className="poko-btn poko-btn-ghost"
            style={{ width: '100%', height: 36 }}
          >
            Back to Log In
          </button>
        </form>
      </section>
    );
  }

  if (mode === 'onboarding') {
    return (
      <section
        className="poko-card poko-animate-in"
        style={{
          width: '100%',
          padding: '1.6rem',
          borderRadius: 16,
          background: 'color-mix(in srgb, var(--poko-surface) 92%, transparent)',
          backdropFilter: 'blur(12px)',
          border: '1px solid var(--poko-border)',
          boxShadow: '0 24px 56px rgba(0, 0, 0, 0.5)',
        }}
      >
        <h2 style={{ margin: '0 0 0.3rem', fontSize: '1.1rem', fontWeight: 700 }}>
          Finish setting up your account
        </h2>
        <p style={{ margin: '0 0 1.1rem', fontSize: '0.8125rem', color: 'var(--poko-text-muted)' }}>
          {email ? `Signed in with Google (${email}).` : 'Choose your PokoX username and display name.'}
        </p>

        <form onSubmit={submitOnboarding} noValidate style={{ display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
          <label style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
            <span style={labelStyle}>USERNAME</span>
            <input
              type="text"
              className="poko-input"
              value={username}
              onChange={(e) => setUsername(e.target.value)}
              placeholder="Choose a unique username"
              autoComplete="username"
              maxLength={20}
              style={inputStyle}
            />
          </label>

          <label style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
            <span style={labelStyle}>DISPLAY NAME (OPTIONAL)</span>
            <input
              type="text"
              className="poko-input"
              value={displayName}
              onChange={(e) => setDisplayName(e.target.value)}
              placeholder="How others see you"
              autoComplete="nickname"
              maxLength={32}
              style={inputStyle}
            />
          </label>

          <label style={{ display: 'flex', alignItems: 'center', gap: '0.55rem', fontSize: '0.75rem', color: 'var(--poko-text-muted)', cursor: 'pointer' }}>
            <input
              type="checkbox"
              checked={ageConfirmed}
              onChange={(e) => setAgeConfirmed(e.target.checked)}
            />
            <span>I confirm I am at least 13 years old.</span>
          </label>

          <HCaptchaWidget
            onVerify={(tok) => {
              setCaptchaToken(tok);
              setError(null);
            }}
            onExpire={() => setCaptchaToken('')}
            resetSignal={captchaReset}
          />

        {error && (
            <div
              role="alert"
              style={{
                padding: '0.55rem 0.75rem',
                borderRadius: 7,
                background: 'rgba(239, 68, 68, 0.12)',
                border: '1px solid rgba(239, 68, 68, 0.35)',
                color: 'var(--poko-danger)',
                fontSize: '0.75rem',
              }}
            >
              {error}
            </div>
          )}

          <button type="submit" disabled={submitting || !ageConfirmed} className="poko-btn poko-btn-blue" style={{ width: '100%', height: 40 }}>
            {submitting ? 'Creating account...' : 'Continue'}
          </button>

          <button
            type="button"
            disabled={submitting}
            onClick={() => {
              setPendingGoogleToken('');
              setError(null);
              setMode('login');
            }}
            className="poko-btn poko-btn-ghost"
            style={{ width: '100%', height: 36 }}
          >
            Cancel
          </button>
        </form>

      <p style={{ margin: '0.75rem 0 0', fontSize: '0.7rem', color: 'var(--poko-text-dim)', textAlign: 'center', lineHeight: 1.45 }}>
        By continuing, you agree to our{' '}
        <a href="/terms" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>Terms of Service</a>
        {' '}and{' '}
        <a href="/privacy" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>Privacy Policy</a>.
      </p>
      </section>
    );
  }

  return (
    <section
      className="poko-card poko-animate-in"
      style={{
        width: '100%',
        padding: '1.6rem',
        borderRadius: 16,
        background: 'color-mix(in srgb, var(--poko-surface) 92%, transparent)',
        backdropFilter: 'blur(12px)',
        border: '1px solid var(--poko-border)',
        boxShadow: '0 24px 56px rgba(0, 0, 0, 0.5)',
      }}
    >
      <div
        style={{
          display: 'grid',
          gridTemplateColumns: '1fr 1fr',
          background: 'var(--poko-bg)',
          borderRadius: 8,
          border: '1px solid var(--poko-border-muted)',
          padding: 3,
          marginBottom: '1.25rem',
        }}
      >
        <button
          type="button"
          onClick={() => {
            setMode('login');
            setPassword('');
            setError(null);
            setNotice(null);
          }}
          style={{
            height: 32,
            border: 'none',
            borderRadius: 6,
            fontSize: '0.8125rem',
            fontWeight: 600,
            cursor: 'pointer',
            background: mode === 'login' ? 'var(--poko-surface-elevated)' : 'transparent',
            color: mode === 'login' ? 'var(--poko-text)' : 'var(--poko-text-muted)',
          }}
        >
          Log In
        </button>
        <button
          type="button"
          onClick={() => {
            setMode('signup');
            setPassword('');
            setError(null);
            setNotice(null);
          }}
          style={{
            height: 32,
            border: 'none',
            borderRadius: 6,
            fontSize: '0.8125rem',
            fontWeight: 600,
            cursor: 'pointer',
            background: mode === 'signup' ? 'var(--poko-surface-elevated)' : 'transparent',
            color: mode === 'signup' ? 'var(--poko-text)' : 'var(--poko-text-muted)',
          }}
        >
          Sign Up
        </button>
      </div>

      <form onSubmit={submitAuth} noValidate autoComplete="off" style={{ display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
        {mode === 'signup' && (
          <>
            <label htmlFor="auth-username" style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
              <span style={labelStyle}>USERNAME</span>
              <input
                id="auth-username"
                name="username"
                type="text"
                className="poko-input"
                value={username}
                onChange={(e) => setUsername(e.target.value)}
                placeholder="Choose a unique username"
                autoComplete="username"
                maxLength={20}
                style={inputStyle}
              />
            </label>

            <label htmlFor="auth-display-name" style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
              <span style={labelStyle}>DISPLAY NAME (OPTIONAL)</span>
              <input
                id="auth-display-name"
                name="displayName"
                type="text"
                className="poko-input"
                value={displayName}
                onChange={(e) => setDisplayName(e.target.value)}
                placeholder="How others see you"
                autoComplete="nickname"
                maxLength={32}
                style={inputStyle}
              />
            </label>
          </>
        )}

        <label htmlFor="auth-email" style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
          <span style={labelStyle}>EMAIL</span>
          <input
            id="auth-email"
            name="email"
            type="email"
            className="poko-input"
            value={email}
            onChange={(e) => setEmail(e.target.value)}
            placeholder="Enter email"
            autoComplete="email"
            style={inputStyle}
          />
        </label>

        <div style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
          <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
            <label htmlFor="auth-password" style={labelStyle}>PASSWORD</label>
            {mode === 'login' && (
              <button
                type="button"
                onClick={() => {
                  setError(null);
                  setNotice(null);
                  setResetSent(false);
                  setMode('forgot');
                }}
                disabled={submitting}
                style={{
                  background: 'none',
                  border: 'none',
                  padding: 0,
                  fontSize: '0.7rem',
                  fontWeight: 600,
                  color: 'var(--poko-blue)',
                  cursor: 'pointer',
                }}
              >
                Forgot password?
              </button>
            )}
          </div>
          <div style={{ position: 'relative', display: 'flex' }}>
            <input
              id="auth-password"
              name="password"
              type={showPassword ? 'text' : 'password'}
              className="poko-input"
              value={password}
              onChange={(e) => setPassword(e.target.value)}
              placeholder="Enter password"
              autoComplete={mode === 'login' ? 'off' : 'new-password'}
              style={{ ...inputStyle, width: '100%', paddingRight: '3.25rem' }}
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
        </div>

        {mode === 'signup' && (
          <label htmlFor="auth-age-confirm" style={{ display: 'flex', alignItems: 'center', gap: '0.55rem', fontSize: '0.75rem', color: 'var(--poko-text-muted)', cursor: 'pointer' }}>
            <input
              id="auth-age-confirm"
              name="ageConfirmed"
              type="checkbox"
              checked={ageConfirmed}
              onChange={(e) => setAgeConfirmed(e.target.checked)}
            />
            <span>I confirm I am at least 13 years old.</span>
          </label>
        )}

        <HCaptchaWidget
          onVerify={(tok) => {
            setCaptchaToken(tok);
            setError(null);
          }}
          onExpire={() => setCaptchaToken('')}
          resetSignal={captchaReset}
        />

        {notice && (
          <div
            role="status"
            style={{
              padding: '0.55rem 0.75rem',
              borderRadius: 7,
              background: 'rgba(16, 185, 129, 0.12)',
              border: '1px solid rgba(16, 185, 129, 0.35)',
              color: 'var(--poko-green)',
              fontSize: '0.75rem',
            }}
          >
            {notice}
          </div>
        )}

        {error && (
          <div
            role="alert"
            style={{
              padding: '0.55rem 0.75rem',
              borderRadius: 7,
              background: 'rgba(239, 68, 68, 0.12)',
              border: '1px solid rgba(239, 68, 68, 0.35)',
              color: 'var(--poko-danger)',
              fontSize: '0.75rem',
            }}
          >
            {error}
          </div>
        )}

        <button
          type="submit"
          disabled={submitting || (mode === 'signup' && !ageConfirmed)}
          className="poko-btn poko-btn-blue"
          style={{ width: '100%', height: 40, marginTop: '0.2rem' }}
        >
          {submitting
            ? mode === 'login'
              ? 'Signing in...'
              : 'Creating account...'
            : mode === 'login'
              ? 'Log In'
              : 'Create Account'}
        </button>
      </form>

      <p style={{ margin: '0.75rem 0 0', fontSize: '0.7rem', color: 'var(--poko-text-dim)', textAlign: 'center', lineHeight: 1.45 }}>
        By continuing, you agree to our{' '}
        <a href="/terms" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>Terms of Service</a>
        {' '}and{' '}
        <a href="/privacy" style={{ color: 'var(--poko-text-muted)', textDecoration: 'underline' }}>Privacy Policy</a>.
      </p>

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
