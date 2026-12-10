import { COPY, Lang } from '../data/content';

interface SpecLedgerProps {
  lang: Lang;
}

export function SpecLedger({ lang }: SpecLedgerProps) {
  const entries = COPY[lang].ledger;

  return (
    <section
      aria-label={lang === 'es' ? 'Especificaciones técnicas' : 'Technical specifications'}
      className="hairline-t hairline-b"
    >
      <div className="max-w-[1220px] mx-auto px-4 sm:px-6 lg:px-8">
        <dl className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-5">
          {entries.map((item, idx) => (
            <div
              key={item.label}
              className={`py-4 sm:py-6 lg:px-5 lg:first:pl-0 lg:last:pr-0 flex flex-col gap-1 border-b border-[var(--border-subtle)] last:border-b-0 lg:border-b-0 ${
                idx > 0 ? 'lg:border-l lg:border-[var(--border-subtle)]' : ''
              } ${idx >= 3 ? 'sm:border-b-0' : ''} ${
                idx === 4 ? 'sm:col-span-2 lg:col-span-1' : ''
              }`}
            >
              <dt className="text-xs font-medium text-[var(--text-secondary)]">
                {item.label}
              </dt>
              <dd className="font-display font-bold text-xl sm:text-2xl tracking-tight text-[var(--text-primary)] tabular-nums">
                {item.value}
              </dd>
              <dd className="font-mono text-[11px] text-[var(--text-muted)]">{item.note}</dd>
            </div>
          ))}
        </dl>
      </div>
    </section>
  );
}
