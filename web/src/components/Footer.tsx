import { COPY, Lang } from '../data/content';
import { GITHUB_RELEASES_URL, GITHUB_REPO_URL } from '../hooks/useGithubRelease';

interface FooterProps {
  lang: Lang;
}

export function Footer({ lang }: FooterProps) {
  const t = COPY[lang].footer;

  return (
    <footer className="px-4 sm:px-6 lg:px-8 py-10 hairline-t">
      <div className="max-w-[1220px] mx-auto flex flex-col sm:flex-row items-start sm:items-center justify-between gap-6">
        <div className="flex items-center gap-3">
          <img
            src="./media/logo.png"
            alt="LoomDesktop"
            className="w-7 h-7 rounded-lg"
          />
          <div>
            <div className="font-display font-bold text-sm text-[var(--text-primary)]">
              LoomDesktop
            </div>
            <div className="font-mono text-[11px] text-[var(--text-muted)]">
              {t.tagline}
            </div>
          </div>
        </div>

        <nav className="flex flex-wrap items-center gap-5 text-xs font-mono text-[var(--text-secondary)]">
          <a
            href={`${GITHUB_REPO_URL}/blob/main/docs/GUIA.md`}
            target="_blank"
            rel="noreferrer"
            className="hover:text-[var(--text-primary)] transition-colors"
          >
            {t.guide}
          </a>
          <a
            href={`${GITHUB_REPO_URL}/blob/main/CHANGELOG.md`}
            target="_blank"
            rel="noreferrer"
            className="hover:text-[var(--text-primary)] transition-colors"
          >
            {t.changelog}
          </a>
          <a
            href={`${GITHUB_REPO_URL}/blob/main/docs/ARCHITECTURE.md`}
            target="_blank"
            rel="noreferrer"
            className="hover:text-[var(--text-primary)] transition-colors"
          >
            {t.architecture}
          </a>
          <a
            href={GITHUB_RELEASES_URL}
            target="_blank"
            rel="noreferrer"
            className="text-[var(--accent)] font-semibold hover:underline"
          >
            {t.releases}
          </a>
        </nav>
      </div>
    </footer>
  );
}
