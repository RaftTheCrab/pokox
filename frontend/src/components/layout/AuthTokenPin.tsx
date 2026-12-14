'use client';

import { useEffect } from 'react';

/**
 * D6 pin: /login keeps its pre-OD-1 look. Setting [data-auth-pin] on <html>
 * re-declares the old dark token values (see the scoped block in globals.css)
 * so the OD-1 token retune cannot shift the auth pages.
 */
export function AuthTokenPin() {
  useEffect(() => {
    document.documentElement.setAttribute('data-auth-pin', '1');
    return () => {
      document.documentElement.removeAttribute('data-auth-pin');
    };
  }, []);

  return null;
}
