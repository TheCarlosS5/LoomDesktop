import { useState } from 'react';
import {
  AlertTriangle,
  ArrowDownToLine,
  ArrowUpRight,
  Check,
  Copy,
  Package,
  RotateCcw,
  ShieldCheck,
  Terminal,
} from 'lucide-react';
import { COPY, Lang } from '../data/content';
import {
  cleanSha256,
  formatBytes,
  GITHUB_RELEASES_URL,
  GITHUB_REPO_URL,
  GithubRelease,
  ReleaseAsset,
} from '../hooks/useGithubRelease';

interface DownloadCenterProps {
  lang: Lang;
  release: GithubRelease;
  recentReleases: GithubRelease[];
  setupAsset: ReleaseAsset;
  portableAsset: ReleaseAsset;
  checksumAsset: ReleaseAsset;
  loading: boolean;
  isLive: boolean;
}

export function DownloadCenter({
  lang,
  release,
  recentReleases,
  setupAsset,
  portableAsset,
  checksumAsset,
  loading,
  isLive,
}: DownloadCenterProps) {
  const [copiedCmd, setCopiedCmd] = useState(false);
  const t = COPY[lang].downloadSection;

  const setupHash = cleanSha256(setupAsset.digest);
  const verifyCommand = `Get-FileHash .\\${setupAsset.name} -Algorithm SHA256`;

  async function handleCopy() {
    try {
      await navigator.clipboard.writeText(verifyCommand);
      setCopiedCmd(true);
      setTimeout(() => setCopiedCmd(false), 2000);
    } catch {
      // Clipboard blocked
    }
  }

  const formattedDate = new Intl.DateTimeFormat(lang === 'es' ? 'es-ES' : 'en-US', {
    year: 'numeric',
    month: 'short',
    day: 'numeric',
  }).format(new Date(release.published_at));

  return (
    <section
      id="descarga"
      className="py-20 sm:py-28"
      style={{ backgroundColor: 'var(--bg-band)' }}
    >
      <div className="max-w-[1220px] mx-auto px-4 sm:px-6 lg:px-8 space-y-14">
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          {/* Left: Giant Version Anchor + Safety Footnotes */}
          <div className="lg:col-span-5 space-y-6">
            <div className="space-y-3">
              <h2 className="font-display font-bold text-3xl sm:text-5xl leading-[1.04] tracking-[-0.03em] text-[var(--text-primary)]">
                {t.heading}
              </h2>
              <p className="text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
                {t.sub}
              </p>
            </div>

            <div className="hairline-t hairline-b py-5 flex items-baseline justify-between gap-4">
              <div>
                <div className="font-display font-extrabold text-4xl sm:text-5xl tracking-tight text-[var(--accent)] tabular-nums">
                  {release.tag_name}
                </div>
                <div className="font-mono text-xs text-[var(--text-muted)] mt-1">
                  {loading
                    ? 'api.github.com…'
                    : isLive
                    ? 'api.github.com · live'
                    : 'github.com/TheCarlosS5/LoomDesktop'}
                </div>
              </div>
              <div className="text-right font-mono text-xs text-[var(--text-secondary)] tabular-nums">
                <div>{t.published}</div>
                <div className="text-[var(--text-primary)] mt-0.5">{formattedDate}</div>
              </div>
            </div>

            <div className="space-y-3 text-xs leading-relaxed text-[var(--text-secondary)]">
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

          {/* Right: Direct GitHub Binary Rows + SHA-256 Strip (no kickers above h3) */}
          <div className="lg:col-span-7 space-y-6">
            {/* Primary Installer Row */}
            <div
              className="rounded-2xl p-6 sm:p-7 flex flex-col sm:flex-row sm:items-center justify-between gap-6"
              style={{
                backgroundColor: 'var(--accent)',
                color: 'var(--accent-ink)',
              }}
            >
              <div className="space-y-1.5">
                <h3 className="font-display font-bold text-2xl leading-tight">
                  {t.installerTitle}
                </h3>
                <p className="text-xs sm:text-sm opacity-90 max-w-md">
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
                className="inline-flex items-center justify-center gap-2 px-6 py-3.5 rounded-full text-sm font-semibold bg-[#0B0C0E] text-[#F5F4F0] hover:bg-[#191C24] transition-colors shrink-0"
              >
                <ArrowDownToLine className="w-4 h-4" strokeWidth={2.2} />
                <span>{t.installerBtn}</span>
              </a>
            </div>

            {/* Secondary Portable Row */}
            <div className="rounded-2xl p-6 sm:p-7 border border-[var(--border-strong)] bg-[var(--bg)] flex flex-col sm:flex-row sm:items-center justify-between gap-6">
              <div className="space-y-1.5">
                <h3 className="font-display font-bold text-xl text-[var(--text-primary)]">
                  {t.portableTitle}
                </h3>
                <p className="text-xs sm:text-sm text-[var(--text-secondary)] max-w-md">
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

            {/* SHA-256 Verification Command Bar */}
            <div className="pt-2 space-y-2.5">
              <div className="flex items-center justify-between gap-4 text-xs">
                <span className="inline-flex items-center gap-1.5 font-mono text-[var(--text-secondary)]">
                  <ShieldCheck className="w-4 h-4 text-[var(--accent-mint)]" />
                  <span>{t.checksumLabel}</span>
                </span>
                <a
                  href={checksumAsset.browser_download_url}
                  target="_blank"
                  rel="noreferrer"
                  className="inline-flex items-center gap-1 font-mono text-[var(--accent)] hover:underline"
                >
                  <span>{t.checksumLink}</span>
                  <ArrowUpRight className="w-3.5 h-3.5" />
                </a>
              </div>

              {setupHash && (
                <div className="font-mono text-xs text-[var(--text-muted)] break-all">
                  SHA256: {setupHash}
                </div>
              )}

              <div className="flex items-center justify-between gap-3 px-3.5 py-2.5 rounded-xl bg-[var(--bg)] border border-[var(--border-subtle)]">
                <div className="flex items-center gap-2.5 min-w-0">
                  <Terminal className="w-4 h-4 text-[var(--accent)] shrink-0" />
                  <code className="text-xs text-[var(--text-primary)] truncate">
                    {verifyCommand}
                  </code>
                </div>
                <button
                  type="button"
                  onClick={handleCopy}
                  className="inline-flex items-center gap-1.5 px-2.5 py-1 rounded-lg text-xs font-mono bg-[var(--bg-elevated)] text-[var(--text-primary)] border border-[var(--border-subtle)] hover:border-[var(--accent)] shrink-0 cursor-pointer"
                >
                  {copiedCmd ? (
                    <>
                      <Check className="w-3.5 h-3.5 text-[var(--accent-mint)]" />
                      <span>{t.copied}</span>
                    </>
                  ) : (
                    <>
                      <Copy className="w-3.5 h-3.5" />
                      <span>{t.copy}</span>
                    </>
                  )}
                </button>
              </div>
            </div>
          </div>
        </div>

        {/* Hairline Release Log */}
        <div className="space-y-3">
          <div className="flex items-center justify-between gap-4">
            <h3 className="font-display font-semibold text-base text-[var(--text-primary)]">
              {t.changelogHeading}
            </h3>
            <a
              href={GITHUB_RELEASES_URL}
              target="_blank"
              rel="noreferrer"
              className="inline-flex items-center gap-1 font-mono text-xs text-[var(--accent)] hover:underline"
            >
              <span>{t.allReleases}</span>
              <ArrowUpRight className="w-3.5 h-3.5" />
            </a>
          </div>

          <div className="hairline-t">
            {recentReleases.map((rel) => {
              const relDate = new Intl.DateTimeFormat(
                lang === 'es' ? 'es-ES' : 'en-US',
                { month: 'short', day: 'numeric', year: 'numeric' }
              ).format(new Date(rel.published_at));

              return (
                <a
                  key={rel.tag_name}
                  href={rel.html_url || `${GITHUB_REPO_URL}/releases`}
                  target="_blank"
                  rel="noreferrer"
                  className="hairline-b py-3.5 grid grid-cols-[84px_1fr_auto] items-center gap-4 group hover:bg-[var(--accent-surface)]/40 px-2 -mx-2 rounded-lg transition-colors"
                >
                  <span className="font-mono text-sm font-semibold text-[var(--accent)] tabular-nums">
                    {rel.tag_name}
                  </span>
                  <span className="text-sm text-[var(--text-primary)] truncate">
                    {rel.name || rel.tag_name}
                  </span>
                  <span className="inline-flex items-center gap-2 font-mono text-xs text-[var(--text-muted)] tabular-nums">
                    <span>{relDate}</span>
                    <ArrowUpRight className="w-3.5 h-3.5 group-hover:text-[var(--accent)] transition-colors" />
                  </span>
                </a>
              );
            })}
          </div>
        </div>
      </div>
    </section>
  );
}
