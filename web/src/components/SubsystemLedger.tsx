import { useState } from 'react';
import { ArrowRight } from 'lucide-react';
import { COPY, Lang, SUBSYSTEMS } from '../data/content';

interface SubsystemLedgerProps {
  lang: Lang;
}

export function SubsystemLedger({ lang }: SubsystemLedgerProps) {
  const [activeId, setActiveId] = useState<string>(SUBSYSTEMS[0].id);
  const t = COPY[lang].subsystemsSection;
  const active = SUBSYSTEMS.find((s) => s.id === activeId) ?? SUBSYSTEMS[0];

  return (
    <section id="arquitectura" className="py-20 sm:py-28 hairline-b">
      <div className="max-w-[1220px] mx-auto px-4 sm:px-6 lg:px-8 space-y-12">
        <div className="max-w-2xl space-y-3">
          <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
            {t.heading}
          </h2>
          <p className="text-base text-[var(--text-secondary)] leading-relaxed">
            {t.sub}
          </p>
        </div>

        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          {/* Left: Clean Hairline Index (no kickers above headings) */}
          <div className="lg:col-span-6 hairline-t">
            {SUBSYSTEMS.map((entry) => {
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
                      <p className="text-sm sm:text-[15px] leading-relaxed text-[var(--text-secondary)]">
                        {lang === 'es' ? entry.summaryEs : entry.summaryEn}
                      </p>
                      <ul className="space-y-2 border-t border-[var(--border-subtle)] pt-3.5">
                        {(lang === 'es' ? entry.specsEs : entry.specsEn).map(
                          (line) => (
                            <li
                              key={line}
                              className="text-xs sm:text-[13px] leading-relaxed text-[var(--text-primary)] flex items-baseline gap-2.5"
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
                      <div className="font-mono text-[11px] text-[var(--text-muted)] pt-1">
                        {entry.module}
                      </div>
                    </div>
                  )}
                </div>
              );
            })}
          </div>

          {/* Right: Sticky Full-Bleed Real Windows 11 Capture Plate */}
          <figure className="lg:col-span-6 lg:sticky lg:top-24 space-y-3">
            <div className="rounded-2xl overflow-hidden border border-[var(--border-strong)] bg-black aspect-[16/10]">
              <img
                key={active.image}
                src={active.image}
                alt={lang === 'es' ? active.titleEs : active.titleEn}
                className="w-full h-full object-cover"
              />
            </div>
            <figcaption className="flex items-center justify-between gap-4 font-mono text-xs text-[var(--text-muted)]">
              <span>{lang === 'es' ? active.plateNoteEs : active.plateNoteEn}</span>
              <span className="text-[var(--accent)] shrink-0">{active.module}</span>
            </figcaption>
          </figure>
        </div>
      </div>
    </section>
  );
}
