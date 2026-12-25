export default function Loading() {
  return (
    <main className="poko-page" aria-busy="true" aria-label="Loading">
      <div className="skeleton" style={{ width: 180, height: 28, marginBottom: '1.25rem' }} />
      <div className="poko-game-grid cols-6">
        {Array.from({ length: 6 }).map((_, i) => (
          <div key={i} className="skeleton" style={{ aspectRatio: '16 / 9', borderRadius: 12 }} />
        ))}
      </div>
    </main>
  );
}
