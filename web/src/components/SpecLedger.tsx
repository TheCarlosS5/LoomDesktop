import { COPY, Lang } from '../data/content';

interface SpecLedgerProps {
  lang: Lang;
}

export function SpecLedger({ lang }: SpecLedgerProps) {
  const t = COPY[lang].performanceSection;

  return (
    <section
      id="rendimiento"
      aria-label={t.heading}
      className="py-20 sm:py-28 hairline-b"
    >
      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8 space-y-10">
        <div className="max-w-2xl space-y-3">
          <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
            {t.heading}
          </h2>
          <p className="text-base sm:text-lg leading-relaxed text-[var(--text-secondary)]">
            {t.sub}
          </p>
        </div>

        <dl className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-5 hairline-t hairline-b">
          {t.metrics.map((item, idx) => (
            <div
              key={item.label}
              className={`py-5 sm:py-7 lg:px-5 lg:first:pl-0 lg:last:pr-0 flex flex-col gap-1.5 border-b border-[var(--border-subtle)] last:border-b-0 lg:border-b-0 ${
                idx > 0 ? 'lg:border-l lg:border-[var(--border-subtle)]' : ''
              } ${idx >= 3 ? 'sm:border-b-0' : ''} ${
                idx === 4 ? 'sm:col-span-2 lg:col-span-1' : ''
              }`}
            >
              <dt className="text-xs sm:text-sm font-medium text-[var(--text-secondary)]">
                {item.label}
              </dt>
              <dd className="font-display font-bold text-2xl sm:text-3xl tracking-tight text-[var(--text-primary)] tabular-nums">
                {item.value}
              </dd>
              <dd className="text-xs sm:text-sm text-[var(--text-muted)]">
                {item.note}
              </dd>
            </div>
          ))}
        </dl>

        <p className="text-xs sm:text-sm text-[var(--text-muted)] max-w-3xl leading-relaxed">
          {t.disclaimer}
        </p>
      </div>
    </section>
  );
}
