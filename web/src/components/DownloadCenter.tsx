import {
  AlertTriangle,
  ArrowDownToLine,
  Package,
  RotateCcw,
} from 'lucide-react';
import { COPY, Lang } from '../data/content';
import {
  formatBytes,
  GithubRelease,
  ReleaseAsset,
} from '../hooks/useGithubRelease';

interface DownloadCenterProps {
  lang: Lang;
  release: GithubRelease;
  setupAsset: ReleaseAsset;
  portableAsset: ReleaseAsset;
  isLive: boolean;
}

export function DownloadCenter({
  lang,
  release,
  setupAsset,
  portableAsset,
  isLive,
}: DownloadCenterProps) {
  const t = COPY[lang].downloadSection;

  const formattedDate = new Intl.DateTimeFormat(lang === 'es' ? 'es-ES' : 'en-US', {
    year: 'numeric',
    month: 'short',
    day: 'numeric',
  }).format(new Date(release.published_at));

  return (
    <section
      id="descarga"
      className="relative isolate overflow-hidden py-20 sm:py-28 hairline-b"
    >
      {/* Golden Forest Valley Backdrop */}
      <div aria-hidden="true" className="absolute inset-0 -z-10">
        <img
          src="./media/forest/forest-gold.jpg"
          alt=""
          loading="lazy"
          className="w-full h-full object-cover opacity-65 scale-105"
        />
        <div
          className="absolute inset-0"
          style={{
            background:
              'linear-gradient(180deg, var(--bg-band) 0%, color-mix(in srgb, var(--bg) 55%, transparent) 48%, var(--bg) 100%)',
          }}
        />
      </div>

      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8">
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          {/* Left: Approachable Download Narrative + 3-Step Micro-Guide */}
          <div className="lg:col-span-5 space-y-6">
            <div className="space-y-3">
              <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.04] tracking-[-0.03em] text-[var(--text-primary)]">
                {t.heading}
              </h2>
              <p className="text-base leading-relaxed text-[var(--text-secondary)]">
                {t.sub}
              </p>
            </div>

            <div className="glass-panel rounded-2xl px-5 py-4 flex items-baseline justify-between gap-4">
              <div>
                <div className="font-display font-extrabold text-4xl sm:text-5xl tracking-tight text-[var(--accent)] tabular-nums">
                  {release.tag_name}
                </div>
                <div className="text-xs sm:text-sm text-[var(--text-secondary)] mt-1">
                  Windows 11 · 64 bits
                </div>
              </div>
              <div className="text-right text-xs sm:text-sm text-[var(--text-secondary)] tabular-nums">
                <div>{t.published}</div>
                <div className="font-medium text-[var(--text-primary)] mt-0.5">
                  {formattedDate}
                </div>
              </div>
            </div>

            <ol className="space-y-2.5 text-sm text-[var(--text-primary)]">
              {t.steps.map((step, i) => (
                <li key={step} className="flex items-start gap-3">
                  <span
                    className="w-6 h-6 rounded-full inline-flex items-center justify-center text-xs font-mono font-semibold shrink-0 mt-0.5"
                    style={{
                      backgroundColor: 'var(--accent-surface)',
                      color: 'var(--accent)',
                    }}
                  >
                    {i + 1}
                  </span>
                  <span className="leading-snug text-[var(--text-secondary)]">{step}</span>
                </li>
              ))}
            </ol>
          </div>

          {/* Right: Direct GitHub Download Actions + Reassurance Notes */}
          <div className="lg:col-span-7 space-y-5">
            {/* Primary Installer */}
            <div
              className="glass-reveal glass-glint rounded-2xl p-6 sm:p-8 flex flex-col sm:flex-row sm:items-center justify-between gap-6 shadow-[var(--shadow-elevated)]"
              style={{
                backgroundColor: 'var(--accent)',
                color: 'var(--accent-ink)',
              }}
            >
              <div className="space-y-2">
                <h3 className="font-display font-bold text-2xl leading-tight">
                  {t.installerTitle}
                </h3>
                <p className="text-sm opacity-90 max-w-md leading-relaxed">
                  {t.installerMeta}
                </p>
                <div className="font-mono text-xs font-medium opacity-85 pt-0.5 tabular-nums">
                  {setupAsset.name} · {formatBytes(setupAsset.size)}
                  {isLive && setupAsset.download_count > 0
                    ? ` · ${setupAsset.download_count} ${t.downloadsCount}`
                    : ''}
                </div>
              </div>

              <a
                href={setupAsset.browser_download_url}
                className="inline-flex items-center justify-center gap-2 px-6 py-3.5 rounded-full text-sm font-semibold bg-[#0C1F17] text-[#F6F3EA] hover:bg-[#163628] transition-colors shrink-0"
              >
                <ArrowDownToLine className="w-4 h-4" strokeWidth={2.2} />
                <span>{t.installerBtn}</span>
              </a>
            </div>

            {/* Secondary Portable */}
            <div className="glass-panel-strong glass-glint rounded-2xl p-6 sm:p-7 flex flex-col sm:flex-row sm:items-center justify-between gap-6">
              <div className="space-y-1.5">
                <h3 className="font-display font-bold text-xl text-[var(--text-primary)]">
                  {t.portableTitle}
                </h3>
                <p className="text-sm text-[var(--text-secondary)] max-w-md">
                  {t.portableMeta}
                </p>
                <div className="font-mono text-xs text-[var(--text-muted)] pt-0.5 tabular-nums">
                  {portableAsset.name} · {formatBytes(portableAsset.size)}
                  {isLive && portableAsset.download_count > 0
                    ? ` · ${portableAsset.download_count} ${t.downloadsCount}`
                    : ''}
                </div>
              </div>

              <a
                href={portableAsset.browser_download_url}
                className="inline-flex items-center justify-center gap-2 px-5 py-3 rounded-full text-sm font-semibold border border-[var(--border-strong)] text-[var(--text-primary)] hover:border-[var(--accent)] hover:text-[var(--accent)] transition-colors shrink-0"
              >
                <Package className="w-4 h-4" strokeWidth={1.75} />
                <span>{t.portableBtn}</span>
              </a>
            </div>

            {/* Clear inline notes inside glass surface */}
            <div className="glass-panel rounded-2xl p-5 grid grid-cols-1 sm:grid-cols-2 gap-4 text-xs sm:text-sm leading-relaxed text-[var(--text-secondary)]">
              <p className="flex items-start gap-2.5">
                <AlertTriangle className="w-4 h-4 text-[var(--accent-warm)] shrink-0 mt-0.5" />
                <span>
                  <strong className="text-[var(--text-primary)] font-semibold">
                    {t.warningTitle}
                  </strong>{' '}
                  {t.warningBody}
                </span>
              </p>
              <p className="flex items-start gap-2.5">
                <RotateCcw className="w-4 h-4 text-[var(--accent)] shrink-0 mt-0.5" />
                <span>
                  <strong className="text-[var(--text-primary)] font-semibold">
                    {t.recoveryTitle}
                  </strong>{' '}
                  {t.recoveryBody}
                </span>
              </p>
            </div>
          </div>
        </div>
      </div>
    </section>
  );
}
