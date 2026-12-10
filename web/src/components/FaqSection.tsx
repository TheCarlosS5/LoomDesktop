import { useState } from 'react';
import { ChevronDown } from 'lucide-react';
import { COPY, FAQ_ITEMS, Lang } from '../data/content';

interface FaqSectionProps {
  lang: Lang;
}

export function FaqSection({ lang }: FaqSectionProps) {
  const [openId, setOpenId] = useState<string>(FAQ_ITEMS[0].id);
  const t = COPY[lang].faqSection;

  return (
    <section
      id="faq"
      className="py-20 sm:py-28 hairline-b"
      style={{ backgroundColor: 'var(--bg-band)' }}
    >
      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8 grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
        <div className="lg:col-span-4 space-y-3 lg:sticky lg:top-24">
          <h2 className="font-display font-bold text-3xl sm:text-4xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
            {t.heading}
          </h2>
          <p className="text-base leading-relaxed text-[var(--text-secondary)]">
            {t.sub}
          </p>
        </div>

        <div className="lg:col-span-8 glass-panel rounded-2xl px-5 sm:px-7 divide-y divide-[var(--border-subtle)]">
          {FAQ_ITEMS.map((item) => {
            const isOpen = openId === item.id;
            return (
              <div key={item.id}>
                <button
                  type="button"
                  onClick={() => setOpenId(isOpen ? '' : item.id)}
                  aria-expanded={isOpen}
                  className="w-full py-5 text-left flex items-center justify-between gap-4 group cursor-pointer"
                >
                  <h3 className="font-display font-semibold text-lg sm:text-xl leading-snug text-[var(--text-primary)] group-hover:text-[var(--accent)] transition-colors">
                    {lang === 'es' ? item.qEs : item.qEn}
                  </h3>
                  <ChevronDown
                    className={`w-5 h-5 shrink-0 text-[var(--text-muted)] transition-transform duration-200 ${
                      isOpen ? 'rotate-180 text-[var(--accent)]' : ''
                    }`}
                    strokeWidth={1.75}
                  />
                </button>
                {isOpen && (
                  <p className="pb-6 pr-6 text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
                    {lang === 'es' ? item.aEs : item.aEn}
                  </p>
                )}
              </div>
            );
          })}
        </div>
      </div>
    </section>
  );
}
