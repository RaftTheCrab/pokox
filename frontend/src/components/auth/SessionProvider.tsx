'use client';

import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useState,
} from 'react';

export interface SessionAvatarColors {
  head: string;
  torso: string;
  arms: string;
  legs: string;
  armL?: string;
  armR?: string;
  legL?: string;
  legR?: string;
}

export interface SessionState {
  loading: boolean;
  authenticated: boolean;
  username: string | null;
  balance: number;
  avatarColors: SessionAvatarColors;
  ownedCount: number;
  equippedIds: string[];
  friendCount: number;
  favoriteCount: number;
  unreadMessages: number;
  refresh: () => void;
}

const DEFAULT_AVATAR_COLORS: SessionAvatarColors = {
  head: '#facc15',
  torso: '#2563eb',
  arms: '#facc15',
  legs: '#1f2937',
};

const SessionContext = createContext<SessionState>({
  loading: true,
  authenticated: false,
  username: null,
  balance: 0,
  avatarColors: DEFAULT_AVATAR_COLORS,
  ownedCount: 0,
  equippedIds: [],
  friendCount: 0,
  favoriteCount: 0,
  unreadMessages: 0,
  refresh: () => {},
});

interface BootstrapResponse {
  authenticated?: boolean;
  username?: string | null;
  balance?: number;
  avatarColors?: { head: string; torso: string; arms?: string; legs?: string };
  ownedCount?: number;
  equippedIds?: string[];
  friendCount?: number;
  favoriteCount?: number;
  unreadMessages?: number;
}

export function SessionProvider({ children }: { children: React.ReactNode }) {
  const [loading, setLoading] = useState(true);
  const [authenticated, setAuthenticated] = useState(false);
  const [username, setUsername] = useState<string | null>(null);
  const [balance, setBalance] = useState<number>(0);
  const [avatarColors, setAvatarColors] = useState<SessionAvatarColors>(DEFAULT_AVATAR_COLORS);
  const [ownedCount, setOwnedCount] = useState<number>(0);
  const [equippedIds, setEquippedIds] = useState<string[]>([]);
  const [friendCount, setFriendCount] = useState<number>(0);
  const [favoriteCount, setFavoriteCount] = useState<number>(0);
  const [unreadMessages, setUnreadMessages] = useState<number>(0);

  const refresh = useCallback(() => {
    fetch('/api/player/bootstrap', { cache: 'no-store' })
      .then((r) => r.json() as Promise<BootstrapResponse>)
      .then((data) => {
        const isAuth = Boolean(data.authenticated && data.username);
        setAuthenticated(isAuth);
        setUsername(isAuth && data.username ? data.username : null);
        if (typeof data.balance === 'number') setBalance(data.balance);
        if (typeof data.ownedCount === 'number') setOwnedCount(data.ownedCount);
        if (Array.isArray(data.equippedIds)) setEquippedIds(data.equippedIds);
        if (typeof data.friendCount === 'number') setFriendCount(data.friendCount);
        if (typeof data.favoriteCount === 'number') setFavoriteCount(data.favoriteCount);
        if (typeof data.unreadMessages === 'number') setUnreadMessages(data.unreadMessages);
        if (data.avatarColors) {
          setAvatarColors({
            head: data.avatarColors.head,
            torso: data.avatarColors.torso,
            arms: data.avatarColors.arms ?? data.avatarColors.head,
            legs: data.avatarColors.legs ?? '#1f2937',
          });
        }
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    refresh();
    window.addEventListener('pokox-state-changed', refresh);
    return () => window.removeEventListener('pokox-state-changed', refresh);
  }, [refresh]);

  const value = useMemo<SessionState>(
    () => ({
      loading,
      authenticated,
      username,
      balance,
      avatarColors,
      ownedCount,
      equippedIds,
      friendCount,
      favoriteCount,
      unreadMessages,
      refresh,
    }),
    [
      loading,
      authenticated,
      username,
      balance,
      avatarColors,
      ownedCount,
      equippedIds,
      friendCount,
      favoriteCount,
      unreadMessages,
      refresh,
    ],
  );

  return <SessionContext.Provider value={value}>{children}</SessionContext.Provider>;
}

export function useSession(): SessionState {
  return useContext(SessionContext);
}
