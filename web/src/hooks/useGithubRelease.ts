import { useEffect, useState } from 'react';

export interface ReleaseAsset {
  name: string;
  size: number;
  download_count: number;
  browser_download_url: string;
  digest?: string | null;
}

export interface GithubRelease {
  tag_name: string;
  name: string;
  published_at: string;
  html_url: string;
  body: string;
  assets: ReleaseAsset[];
}

export const GITHUB_REPO = 'TheCarlosS5/LoomDesktop';
export const GITHUB_REPO_URL = `https://github.com/${GITHUB_REPO}`;
export const GITHUB_RELEASES_URL = `${GITHUB_REPO_URL}/releases/latest`;

const FALLBACK_RELEASE: GithubRelease = {
  tag_name: 'v1.7.1',
  name: 'LoomDesktop v1.7.1',
  published_at: '2026-12-09T20:58:00Z',
  html_url: `${GITHUB_REPO_URL}/releases/tag/v1.7.1`,
  body: 'Uso diario sin sorpresas: barra de tareas, pantalla completa y arranque verificados, más actualizaciones automáticas verificadas por SHA-256.',
  assets: [
    {
      name: 'LoomDesktop-Setup-1.7.1.exe',
      size: 11701183,
      download_count: 3,
      browser_download_url: `${GITHUB_REPO_URL}/releases/download/v1.7.1/LoomDesktop-Setup-1.7.1.exe`,
      digest: null,
    },
    {
      name: 'LoomDesktop-Portable-1.7.1.zip',
      size: 11838723,
      download_count: 1,
      browser_download_url: `${GITHUB_REPO_URL}/releases/download/v1.7.1/LoomDesktop-Portable-1.7.1.zip`,
      digest: null,
    },
    {
      name: 'SHA256SUMS.txt',
      size: 193,
      download_count: 2,
      browser_download_url: `${GITHUB_REPO_URL}/releases/download/v1.7.1/SHA256SUMS.txt`,
      digest: null,
    },
  ],
};

const FALLBACK_RECENT_RELEASES: GithubRelease[] = [
  FALLBACK_RELEASE,
  {
    tag_name: 'v1.7.0',
    name: 'Actualizaciones automáticas + Panel Pixel',
    published_at: '2026-12-09T14:00:00Z',
    html_url: `${GITHUB_REPO_URL}/releases/tag/v1.7.0`,
    body: '',
    assets: [],
  },
  {
    tag_name: 'v1.6.1',
    name: 'Scroll hitboxes + Dock previews',
    published_at: '2026-12-09T10:00:00Z',
    html_url: `${GITHUB_REPO_URL}/releases/tag/v1.6.1`,
    body: '',
    assets: [],
  },
  {
    tag_name: 'v1.6.0',
    name: 'Notificaciones flotantes estilo Pixel',
    published_at: '2026-12-09T06:00:00Z',
    html_url: `${GITHUB_REPO_URL}/releases/tag/v1.6.0`,
    body: '',
    assets: [],
  },
];

export function formatBytes(bytes: number): string {
  if (!bytes || bytes <= 0) return '—';
  const mb = bytes / (1024 * 1024);
  return `${mb.toFixed(2)} MB`;
}

export function cleanSha256(digest?: string | null): string | null {
  if (!digest) return null;
  return digest.replace(/^sha256:/i, '').trim();
}

export function useGithubRelease() {
  const [release, setRelease] = useState<GithubRelease>(FALLBACK_RELEASE);
  const [recentReleases, setRecentReleases] = useState<GithubRelease[]>(
    FALLBACK_RECENT_RELEASES
  );
  const [loading, setLoading] = useState<boolean>(true);
  const [isLive, setIsLive] = useState<boolean>(false);

  useEffect(() => {
    const controller = new AbortController();

    async function load() {
      try {
        const [latestRes, listRes] = await Promise.allSettled([
          fetch(`https://api.github.com/repos/${GITHUB_REPO}/releases/latest`, {
            signal: controller.signal,
            headers: { Accept: 'application/vnd.github+json' },
          }),
          fetch(`https://api.github.com/repos/${GITHUB_REPO}/releases?per_page=4`, {
            signal: controller.signal,
            headers: { Accept: 'application/vnd.github+json' },
          }),
        ]);

        if (latestRes.status === 'fulfilled' && latestRes.value.ok) {
          const latestData = (await latestRes.value.json()) as GithubRelease;
          if (!controller.signal.aborted && latestData?.tag_name && Array.isArray(latestData.assets)) {
            setRelease(latestData);
            setIsLive(true);
          }
        }

        if (listRes.status === 'fulfilled' && listRes.value.ok) {
          const listData = (await listRes.value.json()) as GithubRelease[];
          if (!controller.signal.aborted && Array.isArray(listData) && listData.length > 0) {
            setRecentReleases(listData);
          }
        }
      } catch {
        // Silent fallback to known v1.7.1 release metadata when offline or rate-limited
      } finally {
        if (!controller.signal.aborted) setLoading(false);
      }
    }

    load();
    return () => controller.abort();
  }, []);

  // A missing asset must never point at a different version under the current release tag.
  const asset = (pattern: RegExp): ReleaseAsset =>
    release.assets.find((a) => a?.browser_download_url && pattern.test(a.name)) ??
    { name: release.tag_name, size: 0, download_count: 0, browser_download_url: release.html_url || GITHUB_RELEASES_URL };
  const setupAsset = asset(/setup.*\.exe$/i);
  const portableAsset = asset(/portable.*\.zip$/i);
  const checksumAsset = asset(/sha256sums\.txt$/i);

  return {
    release,
    recentReleases,
    setupAsset,
    portableAsset,
    checksumAsset,
    loading,
    isLive,
  };
}
