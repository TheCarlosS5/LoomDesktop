import { useState } from 'react';
import { ArrowRight } from 'lucide-react';
import { COPY, EXPERIENCE_FEATURES, Lang } from '../data/content';

interface SubsystemLedgerProps {
  lang: Lang;
}

export function SubsystemLedger({ lang }: SubsystemLedgerProps) {
  const [activeId, setActiveId] = useState<string>(EXPERIENCE_FEATURES[0].id);
  const t = COPY[lang].experienceSection;
  const active =
    EXPERIENCE_FEATURES.find((s) => s.id === activeId) ?? EXPERIENCE_FEATURES[0];

  return (
    <section
      id="experiencia"
      className="relative isolate overflow-hidden py-20 sm:py-28 hairline-b"
    >
      {/* Subtle golden forest ambience on edge */}
      <div aria-hidden="true" className="absolute inset-0 -z-10">
        <img
          src="./media/forest/forest-gold.jpg"
          alt=""
          loading="lazy"
          className="w-full h-full object-cover opacity-30 scale-105"
        />
        <div
          className="absolute inset-0"
          style={{
            background:
              'linear-gradient(180deg, var(--bg) 0%, color-mix(in srgb, var(--bg) 74%, transparent) 50%, var(--bg) 100%)',
          }}
        />
      </div>

      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8 space-y-12">
        <div className="max-w-2xl space-y-3">
          <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
            {t.heading}
          </h2>
          <p className="text-base sm:text-lg text-[var(--text-secondary)] leading-relaxed">
            {t.sub}
          </p>
        </div>

        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          {/* Left: Everyday Benefits Index (zero .cpp or Win32 jargon) */}
          <div className="lg:col-span-6 hairline-t">
            {EXPERIENCE_FEATURES.map((entry) => {
              const isOpen = entry.id === active.id;
              return (
                <div key={entry.id} className="hairline-b">
                  <button
                    type="button"
                    onClick={() => setActiveId(entry.id)}
                    aria-expanded={isOpen}
                    className="w-full py-5 text-left flex items-center justify-between gap-4 group cursor-pointer"
                  >
                    <h3
                      className={`font-display font-semibold text-xl sm:text-2xl leading-snug transition-colors ${
                        isOpen
                          ? 'text-[var(--text-primary)]'
                          : 'text-[var(--text-secondary)] group-hover:text-[var(--text-primary)]'
                      }`}
                    >
                      {lang === 'es' ? entry.titleEs : entry.titleEn}
                    </h3>

                    <ArrowRight
                      className={`w-5 h-5 shrink-0 transition-transform duration-200 ${
                        isOpen
                          ? 'text-[var(--accent)] translate-x-0.5'
                          : 'text-[var(--text-muted)] group-hover:text-[var(--text-primary)]'
                      }`}
                      strokeWidth={1.75}
                    />
                  </button>

                  {isOpen && (
                    <div className="pb-6 space-y-4 pr-2">
                      <p className="text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
                        {lang === 'es' ? entry.summaryEs : entry.summaryEn}
                      </p>
                      <ul className="space-y-2.5 border-t border-[var(--border-subtle)] pt-4">
                        {(lang === 'es' ? entry.highlightsEs : entry.highlightsEn).map(
                          (line) => (
                            <li
                              key={line}
                              className="text-sm leading-relaxed text-[var(--text-primary)] flex items-baseline gap-2.5"
                            >
                              <span
                                className="w-1.5 h-1.5 rounded-full shrink-0 translate-y-[-1px]"
                                style={{ backgroundColor: 'var(--accent)' }}
                              />
                              <span>{line}</span>
                            </li>
                          )
                        )}
                      </ul>
                    </div>
                  )}
                </div>
              );
            })}
          </div>

          {/* Right: Sticky Full-Bleed Real Capture Plate in Frosted Glass Bezel */}
          <figure className="glass-reveal lg:col-span-6 lg:sticky lg:top-24 space-y-3">
            <div className="glass-panel glass-glint p-1.5 sm:p-2 rounded-[26px] shadow-[var(--shadow-elevated)]">
              <div className="rounded-[20px] overflow-hidden border border-[var(--border-strong)] bg-black aspect-[16/10]">
                <img
                  key={active.image}
                  src={active.image}
                  alt={lang === 'es' ? active.titleEs : active.titleEn}
                  className="w-full h-full object-cover"
                />
              </div>
            </div>
            <figcaption className="text-xs sm:text-sm text-[var(--text-secondary)] px-1">
              {lang === 'es' ? active.plateNoteEs : active.plateNoteEn}
            </figcaption>
          </figure>
        </div>
      </div>
    </section>
  );
}
