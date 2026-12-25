import { Skeleton, SkeletonCard } from '@/components/ui/Skeleton';

export default function HomeLoading() {
  return (
    <main className="discovery-page roblox-home" aria-busy="true" aria-label="Loading home">
      <Skeleton width={170} height={14} radius={8} style={{ marginBottom: '1rem' }} />
      <div className="game-grid">
        {[0, 1, 2, 3].map((item) => (
          <SkeletonCard key={item} />
        ))}
      </div>

      <Skeleton width={170} height={14} radius={8} style={{ margin: '1.6rem 0 1rem' }} />
      <div className="game-grid">
        {[4, 5, 6, 7].map((item) => (
          <SkeletonCard key={item} />
        ))}
      </div>
    </main>
  );
}
