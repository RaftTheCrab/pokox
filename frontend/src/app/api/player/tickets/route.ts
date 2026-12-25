import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { randomUUID } from 'node:crypto';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  isPgConfigured,
  pgCreateTicket,
  pgListTicketsForUser,
} from '@/lib/server/bff-pg-store';

const TICKETS_COOKIE = 'pokox_tickets_v1';
const MAX_TICKETS = 20;
const MAX_BODY_BYTES = 900_000;
const MAX_SCREENSHOT_CHARS = 750_000;
const VALID_CATEGORIES = new Set(['account', 'safety', 'bug', 'publishing', 'billing']);
const VALID_PRIORITIES = new Set(['low', 'normal', 'high', 'urgent']);
const VALID_PLATFORMS = new Set(['web', 'windows', 'macos', 'linux', 'studio']);
const EMAIL_RE = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;
const SCREENSHOT_RE = /^data:image\/(png|jpeg|webp);base64,/i;

export interface SupportTicket {
  id: string;
  subject: string;
  category: 'account' | 'safety' | 'bug' | 'publishing' | 'billing';
  message: string;
  status: 'open';
  contactEmail?: string;
  priority?: 'low' | 'normal' | 'high' | 'urgent';
  platform?: 'web' | 'windows' | 'macos' | 'linux' | 'studio';
  referenceUrl?: string;
  screenshotDataUrl?: string;
  createdAt: string;
}

function sanitizeTickets(raw: unknown): SupportTicket[] {
  if (!Array.isArray(raw)) return [];
  const out: SupportTicket[] = [];
  for (const item of raw) {
    if (!item || typeof item !== 'object') continue;
    const rec = item as Partial<SupportTicket>;
    if (
      typeof rec.id !== 'string' ||
      typeof rec.subject !== 'string' ||
      typeof rec.category !== 'string' ||
      !VALID_CATEGORIES.has(rec.category) ||
      typeof rec.message !== 'string' ||
      typeof rec.createdAt !== 'string'
    ) {
      continue;
    }
    out.push({
      id: rec.id.slice(0, 64),
      subject: rec.subject.slice(0, 100),
      category: rec.category as SupportTicket['category'],
      message: rec.message.slice(0, 2000),
      status: 'open',
      contactEmail: typeof rec.contactEmail === 'string' && EMAIL_RE.test(rec.contactEmail) ? rec.contactEmail.slice(0, 254) : undefined,
      priority: typeof rec.priority === 'string' && VALID_PRIORITIES.has(rec.priority) ? (rec.priority as SupportTicket['priority']) : 'normal',
      platform: typeof rec.platform === 'string' && VALID_PLATFORMS.has(rec.platform) ? (rec.platform as SupportTicket['platform']) : 'web',
      referenceUrl: typeof rec.referenceUrl === 'string' && /^https?:\/\//i.test(rec.referenceUrl) ? rec.referenceUrl.slice(0, 300) : undefined,
      screenshotDataUrl: typeof rec.screenshotDataUrl === 'string' && SCREENSHOT_RE.test(rec.screenshotDataUrl) ? rec.screenshotDataUrl : undefined,
      createdAt: rec.createdAt,
    });
    if (out.length >= MAX_TICKETS) break;
  }
  return out;
}

async function readTicketsFromCookie(): Promise<SupportTicket[]> {
  try {
    const jar = await cookies();
    const raw = jar.get(TICKETS_COOKIE)?.value;
    if (!raw || raw.length > 16384) return [];
    return sanitizeTickets(JSON.parse(raw));
  } catch {
    return [];
  }
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, tickets: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const ownerKey = session.uid ?? session.username;
  const upstream = await forwardToControlPlane<{ tickets: SupportTicket[] }>(
    `/v1/player/tickets?user=${encodeURIComponent(ownerKey)}`,
  );
  if (upstream.ok && Array.isArray(upstream.data?.tickets)) {
    return NextResponse.json(
      { authenticated: true, tickets: upstream.data.tickets },
      { headers: privateNoStoreHeaders() },
    );
  }
  const tickets = isPgConfigured()
    ? await pgListTicketsForUser(ownerKey)
    : await readTicketsFromCookie();
  return NextResponse.json(
    { authenticated: true, tickets },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body.' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large. Try a smaller screenshot.' }, { status: 413 });
  }

  let body: {
    subject?: unknown;
    category?: unknown;
    message?: unknown;
    contactEmail?: unknown;
    priority?: unknown;
    platform?: unknown;
    referenceUrl?: unknown;
    screenshotDataUrl?: unknown;
  } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const subject = typeof body.subject === 'string' ? body.subject.trim() : '';
  const category = typeof body.category === 'string' ? body.category.trim().toLowerCase() : '';
  const message = typeof body.message === 'string' ? body.message.trim() : '';
  const contactEmail = typeof body.contactEmail === 'string' ? body.contactEmail.trim() : '';
  const priority = typeof body.priority === 'string' ? body.priority.trim().toLowerCase() : 'normal';
  const platform = typeof body.platform === 'string' ? body.platform.trim().toLowerCase() : 'web';
  const referenceUrl = typeof body.referenceUrl === 'string' ? body.referenceUrl.trim() : '';
  const screenshotDataUrl = typeof body.screenshotDataUrl === 'string' ? body.screenshotDataUrl.trim() : '';

  if (subject.length < 3 || subject.length > 100) {
    return NextResponse.json({ error: 'Subject must be 3–100 characters.' }, { status: 400 });
  }
  if (!VALID_CATEGORIES.has(category)) {
    return NextResponse.json({ error: 'Invalid ticket category.' }, { status: 400 });
  }
  if (message.length < 10 || message.length > 2000) {
    return NextResponse.json({ error: 'Message must be 10–2000 characters.' }, { status: 400 });
  }
  if (!contactEmail || !EMAIL_RE.test(contactEmail) || contactEmail.length > 254) {
    return NextResponse.json({ error: 'Please enter a valid contact email address.' }, { status: 400 });
  }
  if (!VALID_PRIORITIES.has(priority)) {
    return NextResponse.json({ error: 'Invalid priority level.' }, { status: 400 });
  }
  if (!VALID_PLATFORMS.has(platform)) {
    return NextResponse.json({ error: 'Invalid platform.' }, { status: 400 });
  }
  if (referenceUrl && (!/^https?:\/\//i.test(referenceUrl) || referenceUrl.length > 300)) {
    return NextResponse.json({ error: 'Reference URL must start with http:// or https://.' }, { status: 400 });
  }
  if (
    screenshotDataUrl &&
    (!SCREENSHOT_RE.test(screenshotDataUrl) || screenshotDataUrl.length > MAX_SCREENSHOT_CHARS)
  ) {
    return NextResponse.json({ error: 'Screenshot must be a PNG, JPG, or WebP image under 500 KB.' }, { status: 400 });
  }

  const ownerKey = session.uid ?? session.username;
  const payload = {
    subject,
    category,
    message,
    contactEmail,
    priority,
    platform,
    referenceUrl: referenceUrl || undefined,
    screenshotDataUrl: screenshotDataUrl || undefined,
  };

  const upstream = await forwardToControlPlane<{ created: boolean; ticket: SupportTicket; tickets: SupportTicket[] }>(
    `/v1/player/tickets?user=${encodeURIComponent(ownerKey)}`,
    { method: 'POST', body: payload },
  );
  if (upstream.ok && upstream.data?.ticket) {
    return NextResponse.json(
      { created: true, ticket: upstream.data.ticket, tickets: Array.isArray(upstream.data.tickets) ? upstream.data.tickets : [upstream.data.ticket] },
      { status: 201, headers: privateNoStoreHeaders() },
    );
  }

  if (isPgConfigured()) {
    const { ticket, tickets } = await pgCreateTicket(
      ownerKey,
      subject,
      category as SupportTicket['category'],
      message,
      {
        contactEmail,
        priority: priority as SupportTicket['priority'],
        platform: platform as SupportTicket['platform'],
        referenceUrl: referenceUrl || undefined,
        screenshotDataUrl: screenshotDataUrl || undefined,
      },
    );
    return NextResponse.json(
      { created: true, ticket, tickets },
      { status: 201, headers: privateNoStoreHeaders() },
    );
  }

  const ticket: SupportTicket = {
    id: `tkt_${randomUUID().slice(0, 8)}`,
    subject,
    category: category as SupportTicket['category'],
    message,
    status: 'open',
    contactEmail,
    priority: priority as SupportTicket['priority'],
    platform: platform as SupportTicket['platform'],
    referenceUrl: referenceUrl || undefined,
    screenshotDataUrl: undefined,
    createdAt: new Date().toISOString(),
  };

  const current = await readTicketsFromCookie();
  const next = [ticket, ...current].slice(0, MAX_TICKETS);

  const res = NextResponse.json(
    { created: true, ticket, tickets: next },
    { status: 201, headers: privateNoStoreHeaders() },
  );
  res.cookies.set(TICKETS_COOKIE, JSON.stringify(next), {
    httpOnly: true,
    sameSite: 'lax',
    secure: process.env.NODE_ENV === 'production',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}
