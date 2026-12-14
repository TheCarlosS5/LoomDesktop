import { Fragment, useState } from 'react';
import {
  ArrowUpRight,
  Check,
  Copy,
  ShieldCheck,
  Terminal,
} from 'lucide-react';
import { COPY, Lang, SHORTCUTS, ShortcutItem } from '../data/content';
import {
  cleanSha256,
  GITHUB_RELEASES_URL,
  GITHUB_REPO_URL,
  GithubRelease,
  ReleaseAsset,
} from '../hooks/useGithubRelease';

interface DeveloperSectionProps {
  lang: Lang;
  recentReleases: GithubRelease[];
  setupAsset: ReleaseAsset;
  checksumAsset: ReleaseAsset;
}

const GROUPS: ShortcutItem['group'][] = ['focus', 'panels', 'system'];

export function DeveloperSection({
  lang,
  recentReleases,
  setupAsset,
  checksumAsset,
}: DeveloperSectionProps) {
  const [copiedCmd, setCopiedCmd] = useState(false);
  const t = COPY[lang].devSection;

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

  return (
    <section
      id="desarrolladores"
      className="py-20 sm:py-28"
      style={{ backgroundColor: 'var(--bg-band)' }}
    >
      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8 space-y-16">
        {/* Top split: Architecture specs + SHA-256 verification */}
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          <div className="lg:col-span-5 space-y-5">
            <h2 className="font-display font-bold text-3xl sm:text-4xl leading-[1.06] tracking-[-0.03em] text-[var(--text-primary)]">
              {t.heading}
            </h2>
            <p className="text-sm sm:text-base leading-relaxed text-[var(--text-secondary)]">
              {t.sub}
            </p>
            <div className="flex flex-wrap items-center gap-3 pt-1">
              <a
                href={GITHUB_REPO_URL}
                target="_blank"
                rel="noreferrer"
                className="inline-flex items-center gap-1.5 px-4 py-2 rounded-full text-xs sm:text-sm font-semibold border border-[var(--border-strong)] text-[var(--text-primary)] hover:border-[var(--accent)] hover:text-[var(--accent)] transition-colors"
              >
                <span>{t.sourceRepo}</span>
                <ArrowUpRight className="w-4 h-4" />
              </a>
              <a
                href={`${GITHUB_REPO_URL}/blob/main/docs/ARCHITECTURE.md`}
                target="_blank"
                rel="noreferrer"
                className="inline-flex items-center gap-1 text-xs sm:text-sm font-mono text-[var(--accent)] hover:underline"
              >
                <span>{t.docsArch}</span>
                <ArrowUpRight className="w-3.5 h-3.5" />
              </a>
            </div>
          </div>

          <div className="lg:col-span-7 space-y-6">
            {/* Hairline technical architecture table */}
            <dl className="hairline-t">
              {t.techSpecs.map((spec) => (
                <div
                  key={spec.label}
                  className="hairline-b py-3.5 grid grid-cols-1 sm:grid-cols-[190px_1fr] gap-1.5 sm:gap-4"
                >
                  <dt className="text-xs sm:text-sm font-medium text-[var(--text-secondary)]">
                    {spec.label}
                  </dt>
                  <dd className="font-mono text-xs sm:text-sm text-[var(--text-primary)]">
                    {spec.value}
                  </dd>
                </div>
              ))}
            </dl>

            {/* SHA-256 verification bar */}
            <div className="space-y-2.5 pt-1">
              <div className="flex items-center justify-between gap-4 text-xs sm:text-sm">
                <span className="inline-flex items-center gap-1.5 font-medium text-[var(--text-secondary)]">
                  <ShieldCheck className="w-4 h-4 text-[var(--accent-mint)]" />
                  <span>{t.checksumLabel}</span>
                </span>
                <a
                  href={checksumAsset.browser_download_url}
                  target="_blank"
                  rel="noreferrer"
                  className="inline-flex items-center gap-1 font-mono text-xs text-[var(--accent)] hover:underline"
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

              {setupAsset.size > 0 && (
                <div className="flex items-center justify-between gap-3 px-3.5 py-2.5 rounded-xl bg-[var(--bg)] border border-[var(--border-subtle)]">
                  <div className="flex items-center gap-2.5 min-w-0">
                    <Terminal className="w-4 h-4 text-[var(--accent)] shrink-0" />
                    <code className="text-xs sm:text-sm text-[var(--text-primary)] truncate">
                      {verifyCommand}
                    </code>
                  </div>
                  <button
                    type="button"
                    onClick={handleCopy}
                    className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-lg text-xs font-mono bg-[var(--bg-elevated)] text-[var(--text-primary)] border border-[var(--border-subtle)] hover:border-[var(--accent)] shrink-0 cursor-pointer"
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
              )}
            </div>
          </div>
        </div>

        {/* Full Keyboard Shortcuts Matrix */}
        <div id="atajos" className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start pt-4 hairline-t">
          <div className="lg:col-span-4 space-y-2 pt-2">
            <h3 className="font-display font-bold text-2xl text-[var(--text-primary)]">
              {t.shortcutsTitle}
            </h3>
          </div>

          <div className="lg:col-span-8 space-y-8 pt-2">
            {GROUPS.map((groupKey) => {
              const rows = SHORTCUTS.filter((s) => s.group === groupKey);
              return (
                <div key={groupKey} className="space-y-2">
                  <h4 className="font-mono text-xs uppercase tracking-[0.06em] text-[var(--accent)] pb-1">
                    {t.shortcutsGroups[groupKey]}
                  </h4>
                  <div className="hairline-t">
                    {rows.map((item) => (
                      <div
                        key={item.keys.join('+')}
                        className="hairline-b py-3 flex flex-col sm:flex-row sm:items-center justify-between gap-2 sm:gap-6"
                      >
                        <span className="text-sm text-[var(--text-primary)] leading-snug">
                          {lang === 'es' ? item.es : item.en}
                        </span>
                        <span className="inline-flex items-center gap-1 shrink-0 self-start sm:self-auto">
                          {item.keys.map((k, idx) => (
                            <Fragment key={k}>
                              {idx > 0 && (
                                <span className="font-mono text-xs text-[var(--text-muted)]">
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

        {/* Recent GitHub Release Log */}
        <div className="space-y-3 pt-4 hairline-t">
          <div className="flex items-center justify-between gap-4 pt-2">
            <h3 className="font-display font-semibold text-lg text-[var(--text-primary)]">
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
