import type { SVGProps } from 'react';

const paths = {
  home: <><path d="m3 10 9-7 9 7v10H14v-6h-4v6H3z" /></>,
  games: <><rect x="3" y="6" width="18" height="13" rx="4" /><path d="M7 10v5m-2.5-2.5h5M16 11h.01M18 14h.01" /></>,
  store: <><path d="M5 7h14l1 14H4zM8 7V5a4 4 0 0 1 8 0v2" /></>,
  avatar: <><circle cx="12" cy="8" r="4" /><path d="M5 21v-2a7 7 0 0 1 14 0v2" /></>,
  create: <><path d="m8 5-7 7 7 7m8-14 7 7-7 7m-3-17-2 20" /></>,
  social: <><circle cx="9" cy="8" r="3" /><path d="M2 21v-2a7 7 0 0 1 14 0v2m1-16a3 3 0 0 1 0 6m2 4a5 5 0 0 1 3 5" /></>,
  search: <><circle cx="10.5" cy="10.5" r="6.5" /><path d="m16 16 5 5" /></>,
  arrow: <><path d="M4 12h16m-6-6 6 6-6 6" /></>,
  download: <><path d="M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5" /></>,
  play: <><path d="m8 4 13 8-13 8z" fill="currentColor" stroke="none" /></>,
  settings: <><path d="m9 3-1 3-3 1-2 4 2 2v4l4 3 3-1 3 1 4-3v-4l2-2-2-4-3-1-1-3z" /><circle cx="12" cy="12" r="3" /></>,
  monitor: <><rect x="2" y="3" width="20" height="14" rx="2" /><path d="M8 21h8m-4-4v4" /></>,
  spark: <><path d="m12 2 3 7 7 3-7 3-3 7-3-7-7-3 7-3z" /></>,
} as const;

export type IconName = keyof typeof paths;

export function Icon({ name, ...props }: { name: IconName } & SVGProps<SVGSVGElement>) {
  return <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true" {...props}>{paths[name]}</svg>;
}
