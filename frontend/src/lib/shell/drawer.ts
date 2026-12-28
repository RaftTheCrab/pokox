// Shell drawer state (OD-1 PR3). The mobile navigation drawer is shared by
// the top bar (hamburger trigger in Navbar) and the drawer itself (rendered
// in SidebarNav), so the state lives in one event-backed store instead of
// lifting it through the root layout. Server snapshot is always closed, so
// hydration is stable.

const DRAWER_CHANGED_EVENT = 'pokox-drawer-changed';

let open = false;
const listeners = new Set<() => void>();

function emit() {
  for (const listener of listeners) listener();
  window.dispatchEvent(new Event(DRAWER_CHANGED_EVENT));
}

export function setDrawerOpen(next: boolean): void {
  if (open === next) return;
  open = next;
  // Attribute hook for CSS: body scroll lock and any drawer-keyed rules.
  document.documentElement.setAttribute('data-drawer', next ? 'open' : 'closed');
  emit();
}

export function toggleDrawer(): void {
  setDrawerOpen(!open);
}

export function isDrawerOpen(): boolean {
  return open;
}

export function subscribeDrawer(listener: () => void): () => void {
  listeners.add(listener);
  return () => listeners.delete(listener);
}
