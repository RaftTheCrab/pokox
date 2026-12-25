export type StoreCategory = 'Accessories' | 'Clothing' | 'Models' | 'Audio';
export type StoreMarket = 'avatar' | 'creator';

export interface StoreItem {
  id: string;
  name: string;
  category: StoreCategory;
  creator: string;
  pricePokoins: number;
  description: string;
  accent: string;
  market: StoreMarket;
}

export const STORE_ITEMS: StoreItem[] = [
  {
    id: 'poko-cap-red',
    name: 'Poko Classic Cap',
    category: 'Accessories',
    creator: 'PokoX',
    pricePokoins: 0,
    description: 'Starter red cap fitted to the standard Poko head attachment point.',
    accent: '#dc2626',
    market: 'avatar',
  },
  {
    id: 'builder-hardhat',
    name: "Builder's Hardhat",
    category: 'Accessories',
    creator: 'PokoX',
    pricePokoins: 150,
    description: 'Safety-yellow hardhat for Poko Studio creators.',
    accent: '#eab308',
    market: 'avatar',
  },
  {
    id: 'studio-hoodie',
    name: 'Studio Blue Hoodie',
    category: 'Clothing',
    creator: 'PokoX',
    pricePokoins: 100,
    description: 'Cobalt hoodie outfit for the standard Poko avatar.',
    accent: '#2563eb',
    market: 'avatar',
  },
  {
    id: 'bakery-apron',
    name: 'Bakery Apron',
    category: 'Clothing',
    creator: 'PokoX',
    pricePokoins: 0,
    description: 'Official Slice A Poko Bakery kitchen apron.',
    accent: '#ea580c',
    market: 'avatar',
  },
  {
    id: 'spawn-pad-v1',
    name: 'Spawn Pad (.pkx)',
    category: 'Models',
    creator: 'PokoX',
    pricePokoins: 0,
    description: 'Deterministic spawn pad prefab ready for Poko Studio scenes.',
    accent: '#475569',
    market: 'creator',
  },
  {
    id: 'jump-sfx-pack',
    name: 'Classic Jump & Coin SFX',
    category: 'Audio',
    creator: 'PokoX',
    pricePokoins: 50,
    description: 'Lightweight procedural sound effects for Mute games.',
    accent: '#16a34a',
    market: 'creator',
  },
];

export const AVATAR_STORE_ITEMS: StoreItem[] = STORE_ITEMS.filter((item) => item.market === 'avatar');
export const CREATOR_STORE_ITEMS: StoreItem[] = STORE_ITEMS.filter((item) => item.market === 'creator');

export const STORE_ITEM_PREVIEW: Record<string, { src: string; mode?: 'cover' | 'contain' | 'icon' }> = {
  'poko-cap-red': { src: '/images/showcase/poko-head.png', mode: 'cover' },
  'builder-hardhat': { src: '/images/showcase/poko-character.png', mode: 'cover' },
  'studio-hoodie': { src: '/images/showcase/poko-walk.png', mode: 'cover' },
  'bakery-apron': { src: '/images/showcase/bakery-bun.png', mode: 'contain' },
  'spawn-pad-v1': { src: '/images/showcase/goal-pad.png', mode: 'cover' },
  'jump-sfx-pack': { src: '/icons/poko/studio/audio.png', mode: 'icon' },
};
