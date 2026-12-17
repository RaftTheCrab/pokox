import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { SOCIAL_COOKIE_NAME, type FriendEntry } from '@/lib/social/friend-entry';

// Existing import surface: the social page imports FriendEntry from this route.
// Kept as a re-export while callers migrate to the shared module.
export type { FriendEntry };

const DEFAULT_FRIENDS: FriendEntry[] = [
  { username: 'PokoBuilder', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery' },
  { username: 'MuteDev', status: 'online' },
];

async function readFriends(): Promise<FriendEntry[]> {
  const store = await cookies();
  const raw = store.get(SOCIAL_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<FriendEntry[]>(raw);
  return Array.isArray(parsed) ? parsed : DEFAULT_FRIENDS;
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, friends: [] });
  }
  const friends = await readFriends();
  return NextResponse.json({ authenticated: true, friends });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { action?: unknown; username?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const target = typeof body.username === 'string' ? body.username.trim() : '';
  if (target.length < 3 || target.length > 32) {
    return NextResponse.json({ error: 'Username must be 3–32 characters.' }, { status: 400 });
  }

  let friends = await readFriends();
  if (body.action === 'add') {
    if (target.toLowerCase() === session.username.toLowerCase()) {
      return NextResponse.json({ error: 'Cannot add yourself.' }, { status: 400 });
    }
    if (!friends.some((f) => f.username.toLowerCase() === target.toLowerCase())) {
      const added: FriendEntry = { username: target, status: 'online' };
      friends = [added, ...friends].slice(0, 50);
    }
  } else if (body.action === 'remove') {
    friends = friends.filter((f) => f.username.toLowerCase() !== target.toLowerCase());
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const res = NextResponse.json({ friends });
  res.cookies.set(SOCIAL_COOKIE_NAME, sealSignedJson(friends), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}
