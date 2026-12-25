export function isSameOriginRequest(req: Request): boolean {
  const origin = req.headers.get('origin');
  const host = req.headers.get('x-forwarded-host') ?? req.headers.get('host');

  if (!origin) {
    // Non-browser clients or same-origin requests without Origin header: check Sec-Fetch-Site if present.
    // P6 D5 (wave row 9 / P1-4): `same-site` no longer passes. A sibling
    // subdomain (site A under the same registrable domain) is not this
    // origin, and a hostile page on one subdomain must not ride the portal's
    // cookies onto another. Modern browsers send Sec-Fetch-Site on every
    // navigational/POST request, so a cross-site browser attack cannot
    // suppress the header — it either says same-origin (allowed) or it is
    // refused. Residual, accepted: a request carrying NEITHER header is
    // still allowed (non-browser clients — curl, scripts — and pre-2020
    // browsers); scripts are not a CSRF vector, and the pre-2020 browser
    // population is the written residual in the P6 D5 wave report.
    const fetchSite = req.headers.get('sec-fetch-site');
    return !fetchSite || fetchSite === 'same-origin' || fetchSite === 'none';
  }

  if (!host) return false;

  try {
    const parsedOrigin = new URL(origin);
    return parsedOrigin.host === host;
  } catch {
    return false;
  }
}
