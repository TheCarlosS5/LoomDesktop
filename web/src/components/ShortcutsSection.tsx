import { Fragment } from 'react';
import { COPY, Lang, SHORTCUTS, ShortcutItem } from '../data/content';

interface ShortcutsSectionProps {
  lang: Lang;
}

const GROUPS: ShortcutItem['group'][] = ['focus', 'panels', 'system'];

export function ShortcutsSection({ lang }: ShortcutsSectionProps) {
  const t = COPY[lang].shortcutsSection;

  return (
    <section id="atajos" className="py-20 sm:py-28 hairline-b">
      <div className="max-w-[1220px] mx-auto px-4 sm:px-6 lg:px-8 grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
        <div className="lg:col-span-4 space-y-3 lg:sticky lg:top-24">
          <h2 className="font-display font-bold text-3xl sm:text-4xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
            {t.heading}
          </h2>
          <p className="text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
            {t.sub}
          </p>
        </div>

        <div className="lg:col-span-8 space-y-10">
          {GROUPS.map((groupKey) => {
            const rows = SHORTCUTS.filter((s) => s.group === groupKey);
            return (
              <div key={groupKey} className="space-y-2">
                <h3 className="font-mono text-[11px] uppercase tracking-[0.08em] text-[var(--accent)] pb-1">
                  {t.groups[groupKey]}
                </h3>
                <div className="hairline-t">
                  {rows.map((item) => (
                    <div
                      key={item.keys.join('+')}
                      className="hairline-b py-3.5 flex flex-col sm:flex-row sm:items-center justify-between gap-2.5 sm:gap-6"
                    >
                      <span className="text-sm text-[var(--text-primary)] leading-snug">
                        {lang === 'es' ? item.es : item.en}
                      </span>
                      <span className="inline-flex items-center gap-1 shrink-0 self-start sm:self-auto">
                        {item.keys.map((k, idx) => (
                          <Fragment key={k}>
                            {idx > 0 && (
                              <span className="font-mono text-[11px] text-[var(--text-muted)]">
                                +
                              </span>
                            )}
                            <kbd className="keycap">{k}</kbd>
                          </Fragment>
                        ))}
                      </span>
                    </div>
                  ))}
                </div>
              </div>
            );
          })}
        </div>
      </div>
    </section>
  );
}
