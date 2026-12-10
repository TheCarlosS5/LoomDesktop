import { useEffect, useState } from 'react';
import { ChevronLeft, ChevronRight, Maximize2, X } from 'lucide-react';
import { COPY, GALLERY_ITEMS, Lang } from '../data/content';

interface GallerySectionProps {
  lang: Lang;
}

type FilterKey = 'all' | 'Bosque' | 'Material 3' | 'Liquid Glass';

export function GallerySection({ lang }: GallerySectionProps) {
  const [filter, setFilter] = useState<FilterKey>('all');
  const [selectedIndex, setSelectedIndex] = useState<number>(0);
  const [lightboxOpen, setLightboxOpen] = useState<boolean>(false);
  const t = COPY[lang].gallerySection;

  const filtered =
    filter === 'all'
      ? GALLERY_ITEMS
      : GALLERY_ITEMS.filter((item) => item.tag === filter);

  const safeIndex = Math.min(selectedIndex, Math.max(0, filtered.length - 1));
  const current = filtered[safeIndex] ?? GALLERY_ITEMS[0];

  useEffect(() => {
    if (!lightboxOpen) return;
    function onKeyDown(e: KeyboardEvent) {
      if (e.key === 'Escape') setLightboxOpen(false);
      if (e.key === 'ArrowRight') {
        setSelectedIndex((i) => (i + 1) % filtered.length);
      }
      if (e.key === 'ArrowLeft') {
        setSelectedIndex((i) => (i - 1 + filtered.length) % filtered.length);
      }
    }
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [lightboxOpen, filtered.length]);

  const filterButtons: { key: FilterKey; label: string }[] = [
    { key: 'all', label: t.filters.all },
    { key: 'Bosque', label: t.filters.forest },
    { key: 'Material 3', label: t.filters.m3e },
    { key: 'Liquid Glass', label: t.filters.glass },
  ];

  return (
    <section
      id="galeria"
      className="relative isolate overflow-hidden py-20 sm:py-28 hairline-b"
    >
      {/* Misty pine forest canopy behind gallery */}
      <div aria-hidden="true" className="absolute inset-0 -z-10">
        <img
          src="./media/forest/forest-mist.jpg"
          alt=""
          loading="lazy"
          className="w-full h-full object-cover opacity-55 scale-105"
        />
        <div
          className="absolute inset-0"
          style={{
            background:
              'linear-gradient(180deg, var(--bg) 0%, color-mix(in srgb, var(--bg-band) 60%, transparent) 50%, var(--bg) 100%)',
          }}
        />
      </div>

      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8 space-y-8">
        <div className="flex flex-col md:flex-row md:items-end justify-between gap-6">
          <div className="max-w-xl space-y-2.5">
            <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
              {t.heading}
            </h2>
            <p className="text-base text-[var(--text-secondary)]">
              {t.sub}
            </p>
          </div>

          <div className="inline-flex flex-wrap gap-1.5 p-1 rounded-full glass-panel">
            {filterButtons.map((btn) => {
              const active = filter === btn.key;
              return (
                <button
                  key={btn.key}
                  type="button"
                  onClick={() => {
                    setFilter(btn.key);
                    setSelectedIndex(0);
                  }}
                  aria-pressed={active}
                  className={`px-3.5 py-1.5 rounded-full text-xs sm:text-sm font-medium transition-colors cursor-pointer ${
                    active
                      ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                      : 'text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                  }`}
                >
                  {btn.label}
                </button>
              );
            })}
          </div>
        </div>

        <div className="space-y-4">
          <div className="glass-reveal glass-panel p-1.5 sm:p-2 rounded-[26px] shadow-[var(--shadow-elevated)]">
            <div className="relative aspect-[16/9] w-full rounded-[20px] overflow-hidden border border-[var(--border-strong)] bg-black">
              <img
                key={current.id}
                src={current.src}
                alt={lang === 'es' ? current.titleEs : current.titleEn}
                className="w-full h-full object-cover"
              />
            </div>
          </div>

          <div className="glass-panel rounded-2xl px-5 py-4 flex flex-col sm:flex-row sm:items-center justify-between gap-4">
            <div className="space-y-1">
              <h3 className="font-display font-semibold text-lg sm:text-xl text-[var(--text-primary)]">
                {lang === 'es' ? current.titleEs : current.titleEn}
              </h3>
              <p className="text-sm sm:text-base text-[var(--text-secondary)]">
                {lang === 'es' ? current.captionEs : current.captionEn}
              </p>
            </div>

            <div className="flex items-center gap-2 shrink-0">
              <span className="font-mono text-xs text-[var(--text-muted)] tabular-nums mr-1">
                {String(safeIndex + 1).padStart(2, '0')} / {String(filtered.length).padStart(2, '0')}
              </span>
              <button
                type="button"
                onClick={() =>
                  setSelectedIndex((safeIndex - 1 + filtered.length) % filtered.length)
                }
                aria-label={lang === 'es' ? 'Anterior' : 'Previous'}
                className="p-2 rounded-full border border-[var(--border-strong)] text-[var(--text-primary)] hover:border-[var(--accent)] cursor-pointer"
              >
                <ChevronLeft className="w-4 h-4" />
              </button>
              <button
                type="button"
                onClick={() => setSelectedIndex((safeIndex + 1) % filtered.length)}
                aria-label={lang === 'es' ? 'Siguiente' : 'Next'}
                className="p-2 rounded-full border border-[var(--border-strong)] text-[var(--text-primary)] hover:border-[var(--accent)] cursor-pointer"
              >
                <ChevronRight className="w-4 h-4" />
              </button>
              <button
                type="button"
                onClick={() => setLightboxOpen(true)}
                aria-label={t.expand}
                className="inline-flex items-center gap-1.5 px-3.5 py-2 rounded-full border border-[var(--border-strong)] text-[var(--text-primary)] hover:border-[var(--accent)] text-xs font-medium cursor-pointer"
              >
                <Maximize2 className="w-3.5 h-3.5" />
                <span>{t.expand}</span>
              </button>
            </div>
          </div>
        </div>

        <div
          role="listbox"
          aria-label={t.heading}
          className="grid grid-cols-2 sm:grid-cols-4 lg:grid-cols-8 gap-3 pt-2 hairline-t"
        >
          {filtered.map((item, idx) => {
            const isSelected = idx === safeIndex;
            return (
              <button
                key={item.id}
                type="button"
                role="option"
                aria-selected={isSelected}
                onClick={() => setSelectedIndex(idx)}
                className="group text-left space-y-2 pt-2.5 cursor-pointer"
              >
                <div
                  className={`aspect-[16/10] rounded-xl overflow-hidden bg-black transition-all ${
                    isSelected
                      ? 'ring-2 ring-[var(--accent)] ring-offset-2 ring-offset-[var(--bg-band)]'
                      : 'border border-[var(--border-subtle)] opacity-75 group-hover:opacity-100'
                  }`}
                >
                  <img
                    src={item.src}
                    alt={lang === 'es' ? item.titleEs : item.titleEn}
                    loading="lazy"
                    className="w-full h-full object-cover"
                  />
                </div>
                <div
                  className={`text-xs leading-tight ${
                    isSelected
                      ? 'text-[var(--accent)] font-semibold'
                      : 'text-[var(--text-secondary)] group-hover:text-[var(--text-primary)]'
                  }`}
                >
                  {lang === 'es' ? item.shortEs : item.shortEn}
                </div>
              </button>
            );
          })}
        </div>
      </div>

      {lightboxOpen && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label={lang === 'es' ? current.titleEs : current.titleEn}
          className="fixed inset-0 z-50 bg-black/90 backdrop-blur-md flex items-center justify-center p-4 sm:p-8"
          onClick={() => setLightboxOpen(false)}
        >
          <div
            className="max-w-6xl w-full space-y-3"
            onClick={(e) => e.stopPropagation()}
          >
            <div className="flex items-center justify-between text-white">
              <div>
                <div className="font-display font-semibold text-base sm:text-lg">
                  {lang === 'es' ? current.titleEs : current.titleEn}
                </div>
                <div className="text-xs sm:text-sm text-white/75">
                  {lang === 'es' ? current.captionEs : current.captionEn}
                </div>
              </div>
              <button
                type="button"
                onClick={() => setLightboxOpen(false)}
                aria-label={lang === 'es' ? 'Cerrar' : 'Close'}
                className="p-2 rounded-full bg-white/10 hover:bg-white/20 text-white cursor-pointer"
              >
                <X className="w-5 h-5" />
              </button>
            </div>

            <div className="relative rounded-2xl overflow-hidden border border-white/15 bg-black">
              <img
                src={current.src}
                alt={lang === 'es' ? current.titleEs : current.titleEn}
                className="w-full max-h-[80vh] object-contain mx-auto"
              />
              {filtered.length > 1 && (
                <>
                  <button
                    type="button"
                    onClick={() =>
                      setSelectedIndex(
                        (safeIndex - 1 + filtered.length) % filtered.length
                      )
                    }
                    aria-label={lang === 'es' ? 'Anterior' : 'Previous'}
                    className="absolute left-3 top-1/2 -translate-y-1/2 p-2.5 rounded-full bg-black/70 text-white border border-white/20 hover:bg-black cursor-pointer"
                  >
                    <ChevronLeft className="w-5 h-5" />
                  </button>
                  <button
                    type="button"
                    onClick={() =>
                      setSelectedIndex((safeIndex + 1) % filtered.length)
                    }
                    aria-label={lang === 'es' ? 'Siguiente' : 'Next'}
                    className="absolute right-3 top-1/2 -translate-y-1/2 p-2.5 rounded-full bg-black/70 text-white border border-white/20 hover:bg-black cursor-pointer"
                  >
                    <ChevronRight className="w-5 h-5" />
                  </button>
                </>
              )}
            </div>
          </div>
        </div>
      )}
    </section>
  );
}
