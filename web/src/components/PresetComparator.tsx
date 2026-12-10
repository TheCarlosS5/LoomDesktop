import { useRef, useState } from 'react';
import { MoveHorizontal } from 'lucide-react';
import { COPY, Lang } from '../data/content';

interface PresetComparatorProps {
  lang: Lang;
}

export function PresetComparator({ lang }: PresetComparatorProps) {
  const [split, setSplit] = useState<number>(52);
  const trackRef = useRef<HTMLDivElement>(null);
  const draggingRef = useRef<boolean>(false);
  const t = COPY[lang].compareSection;

  function updateFromClientX(clientX: number) {
    const el = trackRef.current;
    if (!el) return;
    const rect = el.getBoundingClientRect();
    const pct = ((clientX - rect.left) / rect.width) * 100;
    setSplit(Math.max(4, Math.min(96, Math.round(pct))));
  }

  return (
    <section
      id="presets"
      className="py-20 sm:py-28 hairline-b"
      style={{ backgroundColor: 'var(--bg-band)' }}
    >
      <div className="max-w-[1220px] mx-auto px-4 sm:px-6 lg:px-8 space-y-8">
        {/* Editorial Asymmetric Header */}
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-6 items-end">
          <div className="lg:col-span-7">
            <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.04] tracking-[-0.03em] text-[var(--text-primary)]">
              {t.heading}
            </h2>
          </div>
          <div className="lg:col-span-5 space-y-4">
            <p className="text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
              {t.sub}
            </p>
            <div className="flex flex-wrap items-center gap-2">
              <button
                type="button"
                onClick={() => setSplit(88)}
                className={`px-3 py-1 rounded-full text-xs font-mono transition-colors cursor-pointer ${
                  split >= 70
                    ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                    : 'border border-[var(--border-strong)] text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                }`}
              >
                {t.leftLabel}
              </button>
              <button
                type="button"
                onClick={() => setSplit(50)}
                className={`px-3 py-1 rounded-full text-xs font-mono transition-colors cursor-pointer ${
                  split > 30 && split < 70
                    ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                    : 'border border-[var(--border-strong)] text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                }`}
              >
                50 / 50
              </button>
              <button
                type="button"
                onClick={() => setSplit(12)}
                className={`px-3 py-1 rounded-full text-xs font-mono transition-colors cursor-pointer ${
                  split <= 30
                    ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                    : 'border border-[var(--border-strong)] text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                }`}
              >
                {t.rightLabel}
              </button>
            </div>
          </div>
        </div>

        {/* Clean Unoccluded Split-Curtain Stage + External Marginalia */}
        <div className="space-y-3">
          {/* Marginalia above plate — keeps 100% of ii_bar and Dock unobstructed */}
          <div className="flex items-center justify-between gap-4 font-mono text-xs text-[var(--text-secondary)]">
            <span className="inline-flex items-center gap-2">
              <span
                className="w-2 h-2 rounded-full"
                style={{ backgroundColor: 'var(--accent)' }}
              />
              <span>{t.leftLabel}</span>
            </span>
            <span className="hidden sm:inline text-[var(--text-muted)]">
              {t.dragHint} · {split}% / {100 - split}%
            </span>
            <span className="inline-flex items-center gap-2">
              <span>{t.rightLabel}</span>
              <span className="w-2 h-2 rounded-full bg-[var(--text-primary)]" />
            </span>
          </div>

          <div
            ref={trackRef}
            onPointerDown={(e) => {
              draggingRef.current = true;
              (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
              updateFromClientX(e.clientX);
            }}
            onPointerMove={(e) => {
              if (!draggingRef.current) return;
              updateFromClientX(e.clientX);
            }}
            onPointerUp={() => {
              draggingRef.current = false;
            }}
            onPointerCancel={() => {
              draggingRef.current = false;
            }}
            className="glass-reveal relative aspect-[16/9] w-full rounded-2xl overflow-hidden border border-[var(--border-strong)] bg-black select-none touch-none cursor-ew-resize shadow-[var(--shadow-elevated)]"
          >
            {/* Right / Base layer: macOS Liquid Glass */}
            <img
              src="./media/macos-control-center.png"
              alt={t.rightLabel}
              draggable={false}
              className="absolute inset-0 w-full h-full object-cover"
            />

            {/* Left / Clipped layer: Material 3 Expressive */}
            <img
              src="./media/desktop-osd.png"
              alt={t.leftLabel}
              draggable={false}
              className="absolute inset-0 w-full h-full object-cover"
              style={{ clipPath: `inset(0 ${100 - split}% 0 0)` }}
            />

            {/* Accessible range slider synced with pointer drag */}
            <input
              type="range"
              min={4}
              max={96}
              value={split}
              onChange={(e) => setSplit(Number(e.target.value))}
              aria-label={t.dragHint}
              className="peer sr-only"
            />

            {/* Crisp vertical hairline divider + tactile thumb */}
            <div
              className="absolute top-0 bottom-0 w-0.5 bg-white shadow-[0_0_24px_rgba(0,0,0,0.85)] pointer-events-none peer-focus-visible:[&>div]:ring-2 peer-focus-visible:[&>div]:ring-white peer-focus-visible:[&>div]:ring-offset-2 peer-focus-visible:[&>div]:ring-offset-black"
              style={{ left: `${split}%` }}
            >
              <div
                className="absolute top-1/2 -translate-x-1/2 -translate-y-1/2 w-10 h-10 rounded-full flex items-center justify-center shadow-lg border border-black/20"
                style={{
                  backgroundColor: 'var(--accent)',
                  color: 'var(--accent-ink)',
                }}
              >
                <MoveHorizontal className="w-4 h-4" strokeWidth={2.2} />
              </div>
            </div>
          </div>
        </div>
      </div>
    </section>
  );
}
