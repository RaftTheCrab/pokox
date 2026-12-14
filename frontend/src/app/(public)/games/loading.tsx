export default function GamesLoading() {
  return (
    <main className="discovery-page catalog-page" aria-busy="true" aria-label="Loading experiences">
      <div className="page-heading">
        <div style={{ width: '100%' }}>
          <div className="skeleton skeleton-line" style={{ width: 190, height: 12, marginBottom: 16 }} />
          <div className="skeleton skeleton-line" style={{ width: 'min(620px, 82%)', height: 58 }} />
        </div>
      </div>

      <div
        className="skeleton"
        style={{ height: 46, maxWidth: 440, margin: '1.4rem 0 1rem', borderRadius: 999 }}
      />

      <div className="catalog-skeleton">
        {[0, 1].map((item) => (
          <div className="skeleton-card" key={item}>
            <div className="skeleton skeleton-visual" />
            <div className="skeleton-body">
              <div className="skeleton skeleton-line short" />
              <div className="skeleton skeleton-line" />
              <div className="skeleton skeleton-line" style={{ width: '72%' }} />
            </div>
          </div>
        ))}
      </div>
    </main>
  );
}
