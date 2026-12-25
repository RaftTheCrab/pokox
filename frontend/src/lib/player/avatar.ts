import { cookies } from 'next/headers';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';

export const AVATAR_COOKIE_NAME = 'pokox_avatar';

export interface AvatarColors {
  head: string;
  torso: string;
  arms: string;
  legs: string;
  armL?: string;
  armR?: string;
  legL?: string;
  legR?: string;
}

export const DEFAULT_AVATAR: AvatarColors = {
  head: '#facc15',
  torso: '#3b82f6',
  arms: '#facc15',
  legs: '#1f2937',
};

const HEX_RE = /^#[0-9a-fA-F]{6}$/;

export function sanitizeAvatarColors(input: Partial<AvatarColors> | null | undefined): AvatarColors {
  const arms = input?.arms && HEX_RE.test(input.arms) ? input.arms : DEFAULT_AVATAR.arms;
  const legs = input?.legs && HEX_RE.test(input.legs) ? input.legs : DEFAULT_AVATAR.legs;
  const out: AvatarColors = {
    head: input?.head && HEX_RE.test(input.head) ? input.head : DEFAULT_AVATAR.head,
    torso: input?.torso && HEX_RE.test(input.torso) ? input.torso : DEFAULT_AVATAR.torso,
    arms,
    legs,
  };
  if (input?.armL && HEX_RE.test(input.armL)) out.armL = input.armL;
  if (input?.armR && HEX_RE.test(input.armR)) out.armR = input.armR;
  if (input?.legL && HEX_RE.test(input.legL)) out.legL = input.legL;
  if (input?.legR && HEX_RE.test(input.legR)) out.legR = input.legR;
  return out;
}

export async function readAvatarColorsFromCookies(): Promise<AvatarColors> {
  const store = await cookies();
  const raw = store.get(AVATAR_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<Partial<AvatarColors>>(raw);
  return sanitizeAvatarColors(parsed);
}

export function sealAvatarCookie(colors: AvatarColors): string {
  return sealSignedJson(colors);
}
