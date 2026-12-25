'use client';

import { useEffect, useRef } from 'react';

declare global {
  interface Window {
    hcaptcha?: {
      render: (container: HTMLElement, options: Record<string, unknown>) => string;
      reset: (widgetId?: string) => void;
    };
    pokoxHCaptchaOnLoad?: () => void;
  }
}

interface HCaptchaWidgetProps {
  onVerify: (token: string) => void;
  onExpire: () => void;
  resetSignal?: number;
}

const SCRIPT_ID = 'pokox-hcaptcha-script';

export function HCaptchaWidget({ onVerify, onExpire, resetSignal = 0 }: HCaptchaWidgetProps) {
  const siteKey = process.env.NEXT_PUBLIC_HCAPTCHA_SITE_KEY?.trim() ?? '';
  const containerRef = useRef<HTMLDivElement>(null);
  const widgetIdRef = useRef<string | null>(null);
  const callbacksRef = useRef({ onVerify, onExpire });
  callbacksRef.current = { onVerify, onExpire };

  useEffect(() => {
    if (!siteKey || !containerRef.current) return;

    const renderWidget = () => {
      if (!containerRef.current || !window.hcaptcha || widgetIdRef.current !== null) return;
      widgetIdRef.current = window.hcaptcha.render(containerRef.current, {
        sitekey: siteKey,
        theme: 'dark',
        callback: (token: string) => callbacksRef.current.onVerify(token),
        'expired-callback': () => callbacksRef.current.onExpire(),
        'error-callback': () => callbacksRef.current.onExpire(),
      });
    };

    if (window.hcaptcha?.render) {
      renderWidget();
      return;
    }

    const prevOnLoad = window.pokoxHCaptchaOnLoad;
    window.pokoxHCaptchaOnLoad = () => {
      prevOnLoad?.();
      renderWidget();
    };

    if (!document.getElementById(SCRIPT_ID)) {
      const script = document.createElement('script');
      script.id = SCRIPT_ID;
      script.src = 'https://js.hcaptcha.com/1/api.js?onload=pokoxHCaptchaOnLoad&render=explicit';
      script.async = true;
      script.defer = true;
      document.head.appendChild(script);
    }
  }, [siteKey]);

  useEffect(() => {
    if (resetSignal > 0 && widgetIdRef.current !== null && window.hcaptcha) {
      window.hcaptcha.reset(widgetIdRef.current);
    }
  }, [resetSignal]);

  if (!siteKey) return null;

  return (
    <div
      ref={containerRef}
      style={{ display: 'flex', justifyContent: 'center', minHeight: 78 }}
      aria-label="Human verification"
    />
  );
}
