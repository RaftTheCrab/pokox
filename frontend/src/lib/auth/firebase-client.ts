// OD-8 D2 — Firebase Web SDK init for portal sign-in. Config comes from
// NEXT_PUBLIC_ env vars (build-time public values — these are the project's
// web config, not secrets; the service-account JSON is never referenced).
// Lazy singleton so nothing initializes until a sign-in is attempted.
import { getApps, initializeApp, type FirebaseApp } from 'firebase/app';
import { getAuth, type Auth } from 'firebase/auth';

export class FirebaseConfigError extends Error {}

function requiredConfig(): {
  apiKey: string;
  authDomain: string;
  projectId: string;
  appId: string;
} {
  const apiKey = process.env.NEXT_PUBLIC_FIREBASE_API_KEY;
  const authDomain = process.env.NEXT_PUBLIC_FIREBASE_AUTH_DOMAIN;
  const projectId = process.env.NEXT_PUBLIC_FIREBASE_PROJECT_ID;
  const appId = process.env.NEXT_PUBLIC_FIREBASE_APP_ID;
  if (!apiKey || !authDomain || !projectId || !appId) {
    throw new FirebaseConfigError('Sign-in is not configured.');
  }
  return { apiKey, authDomain, projectId, appId };
}

function getFirebaseApp(): FirebaseApp {
  const existing = getApps()[0];
  if (existing) return existing;
  return initializeApp(requiredConfig());
}

export function getFirebaseAuth(): Auth {
  return getAuth(getFirebaseApp());
}
