export type StoreCategory = 'Accessories' | 'Clothing' | 'Models' | 'Audio';

export interface StoreItem {
  id: string;
  name: string;
  category: StoreCategory;
  creator: string;
  pricePokoins: number;
  description: string;
  accent: string;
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
  },
  {
    id: 'builder-hardhat',
    name: "Builder's Hardhat",
    category: 'Accessories',
    creator: 'PokoX',
    pricePokoins: 150,
    description: 'Safety-yellow hardhat for Poko Studio creators.',
    accent: '#eab308',
  },
  {
    id: 'studio-hoodie',
    name: 'Studio Blue Hoodie',
    category: 'Clothing',
    creator: 'PokoX',
    pricePokoins: 100,
    description: 'Clean cobalt hoodie decal for R6 Poko torsos.',
    accent: '#2563eb',
  },
  {
    id: 'bakery-apron',
    name: 'Bakery Apron',
    category: 'Clothing',
    creator: 'PokoX',
    pricePokoins: 0,
    description: 'Official Slice A Poko Bakery kitchen apron.',
    accent: '#ea580c',
  },
  {
    id: 'spawn-pad-v1',
    name: 'Spawn Pad (.pkx)',
    category: 'Models',
    creator: 'PokoX',
    pricePokoins: 0,
    description: 'Deterministic spawn pad prefab ready for Poko Studio scenes.',
    accent: '#475569',
  },
  {
    id: 'jump-sfx-pack',
    name: 'Classic Jump & Coin SFX',
    category: 'Audio',
    creator: 'PokoX',
    pricePokoins: 50,
    description: 'Lightweight procedural sound effects for Mute games.',
    accent: '#16a34a',
  },
];
