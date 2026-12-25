const MOSAIC_IMAGES = [
  '/images/showcase/arena-preview.png',
  '/images/showcase/bakery-bg.png',
  '/images/showcase/poko-character.png',
  '/images/showcase/arena-detail.png',
  '/images/showcase/goal-pad.png',
  '/images/showcase/poko-walk.png',
  '/images/showcase/arena-preview.png',
  '/images/showcase/bakery-bg.png',
  '/images/showcase/poko-head.png',
  '/images/showcase/arena-detail.png',
  '/images/showcase/poko-character.png',
  '/images/showcase/goal-pad.png',
  '/images/showcase/bakery-bg.png',
  '/images/showcase/poko-walk.png',
  '/images/showcase/arena-preview.png',
  '/images/showcase/poko-head.png',
];

export function MosaicBackdrop() {
  return (
    <>
      <div className="poko-mosaic-layer" aria-hidden="true">
        {MOSAIC_IMAGES.map((src, i) => (
          <div key={`${src}-${i}`} className="poko-mosaic-tile">
            <img src={src} alt="" loading="lazy" />
          </div>
        ))}
      </div>
      <div className="poko-mosaic-scrim" aria-hidden="true" />
    </>
  );
}
