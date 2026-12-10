import { useEffect, useMemo, useRef, useState } from 'react';
import {
  ArrowDown,
  ArrowDownToLine,
  Code2,
  Compass,
  FolderOpen,
  Music,
  Package,
  Settings,
  ShieldCheck,
  Terminal,
  Wifi,
} from 'lucide-react';
import { COPY, HCT_SEEDS, HctSeed, Lang, ThemePreset } from '../data/content';
import {
  formatBytes,
  GithubRelease,
  ReleaseAsset,
} from '../hooks/useGithubRelease';

interface InterlockingHeroProps {
  lang: Lang;
  theme: ThemePreset;
  seed: HctSeed;
  onChangeSeed: (seed: HctSeed) => void;
  release: GithubRelease;
  setupAsset: ReleaseAsset;
  portableAsset: ReleaseAsset;
  isLive: boolean;
}

type Point = [number, number];
type BarStyle = 'continuous' | 'floating' | 'pills';

function buildRoundedPath(points: Point[], radius = 26): string {
  const n = points.length;
  if (n < 3) return '';
  const parts: string[] = [];

  for (let i = 0; i < n; i++) {
    const prev = points[(i - 1 + n) % n];
    const curr = points[i];
    const next = points[(i + 1) % n];

    const v1x = prev[0] - curr[0];
    const v1y = prev[1] - curr[1];
    const len1 = Math.hypot(v1x, v1y);

    const v2x = next[0] - curr[0];
    const v2y = next[1] - curr[1];
    const len2 = Math.hypot(v2x, v2y);

    const r = Math.min(radius, len1 * 0.42, len2 * 0.42);
    const p1x = curr[0] + (v1x / len1) * r;
    const p1y = curr[1] + (v1y / len1) * r;
    const p2x = curr[0] + (v2x / len2) * r;
    const p2y = curr[1] + (v2y / len2) * r;

    if (i === 0) {
      parts.push(`M ${p1x.toFixed(1)} ${p1y.toFixed(1)}`);
    } else {
      parts.push(`L ${p1x.toFixed(1)} ${p1y.toFixed(1)}`);
    }
    parts.push(
      `Q ${curr[0].toFixed(1)} ${curr[1].toFixed(1)} ${p2x.toFixed(1)} ${p2y.toFixed(1)}`
    );
  }
  parts.push('Z');
  return parts.join(' ');
}

function buildNormalizedClipPath(
  points: Point[],
  box: { x: number; y: number; w: number; h: number },
  radius = 26
): string {
  const n = points.length;
  if (n < 3) return '';
  const parts: string[] = [];

  for (let i = 0; i < n; i++) {
    const prev = points[(i - 1 + n) % n];
    const curr = points[i];
    const next = points[(i + 1) % n];

    const v1x = prev[0] - curr[0];
    const v1y = prev[1] - curr[1];
    const len1 = Math.hypot(v1x, v1y);

    const v2x = next[0] - curr[0];
    const v2y = next[1] - curr[1];
    const len2 = Math.hypot(v2x, v2y);

    const r = Math.min(radius, len1 * 0.42, len2 * 0.42);
    const p1x = (curr[0] + (v1x / len1) * r - box.x) / box.w;
    const p1y = (curr[1] + (v1y / len1) * r - box.y) / box.h;
    const cx = (curr[0] - box.x) / box.w;
    const cy = (curr[1] - box.y) / box.h;
    const p2x = (curr[0] + (v2x / len2) * r - box.x) / box.w;
    const p2y = (curr[1] + (v2y / len2) * r - box.y) / box.h;

    if (i === 0) {
      parts.push(`M ${p1x.toFixed(4)} ${p1y.toFixed(4)}`);
    } else {
      parts.push(`L ${p1x.toFixed(4)} ${p1y.toFixed(4)}`);
    }
    parts.push(
      `Q ${cx.toFixed(4)} ${cy.toFixed(4)} ${p2x.toFixed(4)} ${p2y.toFixed(4)}`
    );
  }
  parts.push('Z');
  return parts.join(' ');
}

const TILE_TITLE_PTS: Point[] = [
  [0, 0],
  [594, 0],
  [594, 134],
  [526, 224],
  [526, 358],
  [0, 358],
];

const TILE_TOP_IMG_PTS: Point[] = [
  [610, 0],
  [1200, 0],
  [1200, 376],
  [976, 428],
  [604, 428],
  [542, 364],
  [542, 228],
  [610, 138],
];

const TILE_BOTTOM_IMG_PTS: Point[] = [
  [0, 374],
  [530, 374],
  [598, 444],
  [960, 444],
  [770, 650],
  [0, 650],
];

const TILE_PRODUCT_PTS: Point[] = [
  [980, 444],
  [1200, 392],
  [1200, 650],
  [790, 650],
];

const BOXES = {
  title: { x: 0, y: 0, w: 594, h: 358 },
  topImg: { x: 542, y: 0, w: 658, h: 428 },
  bottomImg: { x: 0, y: 374, w: 960, h: 276 },
  product: { x: 790, y: 392, w: 410, h: 258 },
};

const DOCK_APPS = [
  { id: 'terminal', label: 'Terminal', icon: Terminal },
  { id: 'files', label: 'Archivos', icon: FolderOpen },
  { id: 'browser', label: 'Navegador', icon: Compass },
  { id: 'code', label: 'Editor', icon: Code2 },
  { id: 'settings', label: 'Ajustes', icon: Settings },
] as const;

export function InterlockingHero({
  lang,
  theme,
  seed,
  onChangeSeed,
  release,
  setupAsset,
  portableAsset,
  isLive,
}: InterlockingHeroProps) {
  const t = COPY[lang].hero;
  const [surfaceId, setSurfaceId] = useState<string>('m3e');
  const [barStyle, setBarStyle] = useState<BarStyle>('pills');
  const [activeApp, setActiveApp] = useState<string>('code');
  const [bouncingApp, setBouncingApp] = useState<string | null>(null);
  const [osdMessage, setOsdMessage] = useState<string | null>(null);
  const [glintTick, setGlintTick] = useState<number>(0);
  const osdTimerRef = useRef<number | null>(null);

  useEffect(() => {
    if (theme === 'glass-dark') {
      setSurfaceId('glass');
    } else if (surfaceId === 'glass') {
      setSurfaceId('m3e');
    }
    setGlintTick((n) => n + 1);
  }, [theme]);

  useEffect(() => {
    return () => {
      if (osdTimerRef.current) window.clearTimeout(osdTimerRef.current);
    };
  }, []);

  function flashOsd(msg: string) {
    setOsdMessage(msg);
    if (osdTimerRef.current) window.clearTimeout(osdTimerRef.current);
    osdTimerRef.current = window.setTimeout(() => setOsdMessage(null), 2400);
  }

  function handleSeedPick(nextSeed: HctSeed, label: string) {
    onChangeSeed(nextSeed);
    setGlintTick((n) => n + 1);
    flashOsd(`${t.sandbox.osdSeed} · ${label}`);
  }

  function handlePointerGlass(e: React.PointerEvent<HTMLDivElement>) {
    const rect = e.currentTarget.getBoundingClientRect();
    const x = ((e.clientX - rect.left) / rect.width) * 100;
    const y = ((e.clientY - rect.top) / rect.height) * 100;
    e.currentTarget.style.setProperty('--mx', `${x.toFixed(1)}%`);
    e.currentTarget.style.setProperty('--my', `${y.toFixed(1)}%`);
  }

  function handleBarStyle(nextStyle: BarStyle, label: string) {
    setBarStyle(nextStyle);
    flashOsd(`${t.sandbox.osdBar} · ${label}`);
  }

  function handleDockClick(appId: string, appLabel: string) {
    setActiveApp(appId);
    setBouncingApp(null);
    window.requestAnimationFrame(() => setBouncingApp(appId));
    flashOsd(`${t.sandbox.osdApp} · ${appLabel}`);
  }

  const activeSurface =
    t.surfaceTabs.find((s) => s.id === surfaceId) ?? t.surfaceTabs[0];

  const paths = useMemo(() => {
    return {
      titleSvg: buildRoundedPath(TILE_TITLE_PTS, 26),
      topImgSvg: buildRoundedPath(TILE_TOP_IMG_PTS, 26),
      bottomImgSvg: buildRoundedPath(TILE_BOTTOM_IMG_PTS, 26),
      productSvg: buildRoundedPath(TILE_PRODUCT_PTS, 26),
      titleClip: buildNormalizedClipPath(TILE_TITLE_PTS, BOXES.title, 26),
      topImgClip: buildNormalizedClipPath(TILE_TOP_IMG_PTS, BOXES.topImg, 26),
      bottomImgClip: buildNormalizedClipPath(TILE_BOTTOM_IMG_PTS, BOXES.bottomImg, 26),
      productClip: buildNormalizedClipPath(TILE_PRODUCT_PTS, BOXES.product, 26),
    };
  }, []);

  const renderLiveBar = (compact = false) => {
    const isGlass = theme === 'glass-dark';
    const pillBase =
      'bg-white/8 border border-white/15 backdrop-blur-md text-[#F4F1E8] shadow-[inset_0_1px_0_rgba(255,255,255,0.16)]';

    if (barStyle === 'pills') {
      return (
        <div className="flex items-center justify-between gap-2 w-full">
          <div className={`px-3 py-1 rounded-full text-xs font-medium flex items-center gap-1.5 ${pillBase}`}>
            <span className="w-2 h-2 rounded-full shrink-0" style={{ backgroundColor: 'var(--accent)' }} />
            <span className="truncate">{isGlass ? 'Finder' : 'Escritorio 1'}</span>
          </div>
          {!compact && (
            <div className={`hidden sm:flex px-3 py-1 rounded-full text-xs font-medium items-center gap-1.5 ${pillBase}`}>
              <Music className="w-3.5 h-3.5 shrink-0" style={{ color: 'var(--accent)' }} />
              <span>{lang === 'es' ? 'Música en vivo' : 'Now Playing'}</span>
            </div>
          )}
          <div className={`px-3 py-1 rounded-full text-xs font-mono flex items-center gap-1.5 tabular-nums ${pillBase}`}>
            <Wifi className="w-3.5 h-3.5 shrink-0" style={{ color: 'var(--accent)' }} />
            <span>12:47</span>
          </div>
        </div>
      );
    }

    return (
      <div
        className={`w-full px-3.5 py-1.5 flex items-center justify-between text-xs transition-all duration-200 ${
          barStyle === 'floating' ? 'rounded-full' : 'rounded-lg'
        } ${pillBase}`}
      >
        <div className="flex items-center gap-2 font-medium">
          <span className="w-2 h-2 rounded-full" style={{ backgroundColor: 'var(--accent)' }} />
          <span>{isGlass ? 'Finder' : 'Escritorio 1'}</span>
        </div>
        <div className="hidden sm:flex items-center gap-1.5">
          <span className="w-4 h-1.5 rounded-full" style={{ backgroundColor: 'var(--accent)' }} />
          <span className="w-1.5 h-1.5 rounded-full bg-white/30" />
          <span className="w-1.5 h-1.5 rounded-full bg-white/30" />
        </div>
        <div className="flex items-center gap-2 font-mono tabular-nums">
          <Wifi className="w-3.5 h-3.5" style={{ color: 'var(--accent)' }} />
          <span>12:47</span>
        </div>
      </div>
    );
  };

  const renderDock = () => (
    <div className="inline-flex items-center gap-2 px-3 py-1.5 rounded-2xl bg-white/8 border border-white/12">
      {DOCK_APPS.map((app) => {
        const Icon = app.icon;
        const isOpen = activeApp === app.id;
        const isBouncing = bouncingApp === app.id;
        return (
          <button
            key={app.id}
            type="button"
            onClick={() => handleDockClick(app.id, app.label)}
            title={app.label}
            aria-label={app.label}
            className={`relative w-9 h-9 rounded-xl flex items-center justify-center transition-all duration-200 hover:-translate-y-1 hover:scale-110 cursor-pointer ${
              isBouncing ? 'animate-dock-lift' : ''
            }`}
            style={{
              backgroundColor: isOpen ? 'var(--accent)' : 'rgba(255,255,255,0.08)',
              color: isOpen ? 'var(--accent-ink)' : '#ECEEF5',
            }}
          >
            <Icon className="w-4 h-4" strokeWidth={1.9} />
            {isOpen && (
              <span
                className="absolute -bottom-1 w-1.5 h-1.5 rounded-full"
                style={{ backgroundColor: 'var(--accent)' }}
              />
            )}
          </button>
        );
      })}
    </div>
  );

  return (
    <section className="px-4 sm:px-6 lg:px-8 pt-3 pb-10 sm:pb-14">
      <div className="max-w-[1220px] mx-auto">
        <svg width="0" height="0" className="absolute pointer-events-none" aria-hidden="true">
          <defs>
            <clipPath id="clip-hero-title" clipPathUnits="objectBoundingBox">
              <path d={paths.titleClip} />
            </clipPath>
            <clipPath id="clip-hero-top-image" clipPathUnits="objectBoundingBox">
              <path d={paths.topImgClip} />
            </clipPath>
            <clipPath id="clip-hero-bottom-image" clipPathUnits="objectBoundingBox">
              <path d={paths.bottomImgClip} />
            </clipPath>
            <clipPath id="clip-hero-product" clipPathUnits="objectBoundingBox">
              <path d={paths.productClip} />
            </clipPath>
          </defs>
        </svg>

        {/* DESKTOP INTERLOCKING HERO (lg+) */}
        <div className="hidden lg:block relative w-full aspect-[1200/650]">
          <svg
            viewBox="0 0 1200 650"
            className="absolute inset-0 w-full h-full pointer-events-none"
            aria-hidden="true"
          >
            <path d={paths.titleSvg} fill="var(--surface-hero-title)" />
            <path d={paths.topImgSvg} fill="var(--surface-hero-image-a)" />
            <path d={paths.bottomImgSvg} fill="var(--surface-hero-image-b)" />
            <path d={paths.productSvg} fill="var(--accent)" />
          </svg>

          {/* TILE 1: Consumer-First Title + Thumb + Copy + 2 CTAs */}
          <div
            className="hero-tile absolute flex flex-col justify-center gap-5 xl:gap-7 p-6 xl:p-8"
            style={{
              left: '0%',
              top: '0%',
              width: '49.5%',
              height: '55.07%',
              clipPath: 'url(#clip-hero-title)',
              color: 'var(--hero-title-ink)',
            }}
          >
            <h1 className="font-display font-bold text-[2.45rem] xl:text-[3.05rem] leading-[1.01] tracking-[-0.035em] max-w-[12ch]">
              {t.title}
            </h1>

            <div className="grid grid-cols-[110px_1fr] xl:grid-cols-[118px_1fr] gap-4 items-stretch pr-[10%]">
              <div
                className="rounded-2xl text-[#F4F1E8] border border-black/15 p-3 flex flex-col items-center justify-between text-center"
                style={{ backgroundColor: 'var(--surface-hero-image-a)' }}
              >
                <img
                  src="./media/logo.png"
                  alt="LoomDesktop"
                  className="w-10 h-10 xl:w-11 xl:h-11 rounded-xl object-cover"
                />
                <div>
                  <div
                    className="font-mono text-xs font-semibold tabular-nums"
                    style={{ color: 'var(--accent)' }}
                  >
                    {t.thumbValue}
                  </div>
                  <div className="text-[11.5px] text-white/75 leading-tight mt-0.5">
                    {t.thumbSub}
                  </div>
                </div>
              </div>

              <div className="flex flex-col justify-between gap-3">
                <p
                  className="text-[13px] xl:text-sm leading-relaxed"
                  style={{ color: 'var(--hero-title-muted)' }}
                >
                  {t.description}
                </p>
                <div className="flex flex-wrap items-center gap-2">
                  <a
                    href={setupAsset.browser_download_url}
                    className="glass-glint inline-flex items-center gap-1.5 px-4 py-2 rounded-full text-xs xl:text-sm font-semibold transition-opacity hover:opacity-95"
                    style={{
                      backgroundColor: 'var(--hero-cta-bg)',
                      color: 'var(--hero-cta-ink)',
                    }}
                  >
                    <ArrowDownToLine className="w-3.5 h-3.5" strokeWidth={2.2} />
                    <span>{t.btnPrimary}</span>
                  </a>
                  <a
                    href="#presets"
                    className="inline-flex items-center gap-1.5 px-3.5 py-2 rounded-full text-xs xl:text-sm font-medium transition-colors"
                    style={{
                      color: 'var(--hero-title-ink)',
                      border: '1px solid var(--hero-title-border)',
                    }}
                  >
                    <span>{t.btnSecondary}</span>
                    <ArrowDown className="w-3.5 h-3.5" strokeWidth={1.9} />
                  </a>
                </div>
              </div>
            </div>
          </div>

          {/* TILE 2: Real Unretouched Windows 11 LoomDesktop Capture + Unoccluded Control Rail */}
          <div
            className="hero-tile absolute flex flex-col overflow-hidden bg-[#0E1016]"
            style={{
              left: '45.16%',
              top: '0%',
              width: '54.83%',
              height: '65.84%',
              clipPath: 'url(#clip-hero-top-image)',
            }}
          >
            <div className="flex-1 min-h-0 overflow-hidden bg-[#0A0C12] flex items-center justify-center">
              <img
                key={activeSurface.src}
                src={activeSurface.src}
                alt={`LoomDesktop ${activeSurface.label} en Windows 11`}
                className="w-full h-full object-contain object-right-top"
              />
            </div>

            <div
              className="shrink-0 h-11 pl-[11%] pr-[26%] flex items-center border-t border-white/10"
              style={{ backgroundColor: 'var(--bg-band)' }}
            >
              <div
                role="tablist"
                aria-label="Vistas reales de LoomDesktop"
                className="inline-flex items-center gap-1"
              >
                {t.surfaceTabs.map((tab) => {
                  const selected = tab.id === activeSurface.id;
                  return (
                    <button
                      key={tab.id}
                      type="button"
                      role="tab"
                      aria-selected={selected}
                      onClick={() => setSurfaceId(tab.id)}
                      className={`px-2.5 py-1 rounded-full text-xs font-medium transition-colors cursor-pointer whitespace-nowrap ${
                        selected
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                          : 'text-white/80 hover:text-white'
                      }`}
                    >
                      {tab.label}
                    </button>
                  );
                })}
              </div>
            </div>
          </div>

          {/* TILE 3: Interactive Live Loom Desktop Sandbox with cursor-reactive Glass sheen */}
          <div
            onPointerMove={handlePointerGlass}
            className="hero-tile glass-reactive absolute flex flex-col justify-between p-[2.2%] xl:p-6 text-[#F4F1E8]"
            style={{
              left: '0%',
              top: '57.53%',
              width: '80.0%',
              height: '42.46%',
              clipPath: 'url(#clip-hero-bottom-image)',
              backdropFilter: 'blur(var(--backdrop-blur))',
              WebkitBackdropFilter: 'blur(var(--backdrop-blur))',
            }}
          >
            {glintTick > 0 && (
              <span
                key={`g3-${glintTick}`}
                aria-hidden="true"
                className="animate-glass-sweep pointer-events-none absolute inset-0"
                style={{
                  background:
                    'linear-gradient(112deg, transparent 32%, var(--glass-sheen) 50%, transparent 68%)',
                }}
              />
            )}
            <div className="w-[54%] flex items-center justify-between gap-2 relative z-10">
              <div className="flex items-center gap-1">
                {t.sandbox.styles.map((st) => {
                  const active = barStyle === st.id;
                  return (
                    <button
                      key={st.id}
                      type="button"
                      onClick={() => handleBarStyle(st.id as BarStyle, st.label)}
                      className={`px-2.5 py-1 rounded-full text-xs transition-colors cursor-pointer ${
                        active
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                          : 'bg-white/8 text-white/85 hover:text-white border border-white/12'
                      }`}
                    >
                      {st.label}
                    </button>
                  );
                })}
              </div>

              <div className="flex items-center gap-1.5" role="group" aria-label={t.sandbox.colorLabel}>
                <span className="text-xs text-white/75 mr-0.5 hidden xl:inline">
                  {t.sandbox.colorLabel}
                </span>
                {HCT_SEEDS.map((s) => {
                  const selected = seed === s.id;
                  return (
                    <button
                      key={s.id}
                      type="button"
                      onClick={() =>
                        handleSeedPick(s.id, lang === 'es' ? s.labelEs : s.labelEn)
                      }
                      title={lang === 'es' ? s.labelEs : s.labelEn}
                      aria-label={lang === 'es' ? s.labelEs : s.labelEn}
                      aria-pressed={selected}
                      className={`w-5 h-5 rounded-full transition-transform cursor-pointer border-2 ${
                        selected
                          ? 'scale-115 ring-2 ring-white ring-offset-2 ring-offset-[#0B1A14]'
                          : 'opacity-85 hover:opacity-100 hover:scale-105'
                      }`}
                      style={{
                        background: `linear-gradient(135deg, ${s.ringBg} 38%, ${s.swatch} 38%)`,
                        borderColor: s.swatch,
                      }}
                    />
                  );
                })}
              </div>
            </div>

            <div className="w-[74%] pt-2 border-t border-white/10 flex flex-col justify-between gap-2.5">
              {renderLiveBar()}

              <div className="h-7 flex items-center justify-center">
                <div
                  className={`inline-flex items-center gap-2 px-3.5 py-1 rounded-full bg-black border border-white/15 text-xs text-white transition-all duration-200 ${
                    osdMessage ? 'opacity-100 scale-100' : 'opacity-85 scale-95'
                  }`}
                >
                  <span
                    className="w-1.5 h-1.5 rounded-full shrink-0"
                    style={{ backgroundColor: 'var(--accent)' }}
                  />
                  <span className="truncate">{osdMessage ?? t.sandbox.idleHint}</span>
                </div>
              </div>

              <div className="flex items-center justify-center">{renderDock()}</div>
            </div>
          </div>

          {/* TILE 4: Committed Dynamic Accent Download Tile with Glass Sheen */}
          <div
            className="hero-tile glass-glint absolute"
            style={{
              left: '65.83%',
              top: '60.30%',
              width: '34.16%',
              height: '39.69%',
              clipPath: 'url(#clip-hero-product)',
              color: 'var(--accent-ink)',
            }}
          >
            {glintTick > 0 && (
              <span
                key={`g4-${glintTick}`}
                aria-hidden="true"
                className="animate-glass-sweep pointer-events-none absolute inset-0"
                style={{
                  background:
                    'linear-gradient(112deg, transparent 30%, rgba(255,255,255,0.34) 50%, transparent 70%)',
                }}
              />
            )}
            <div className="w-full h-full flex flex-col justify-end gap-2 xl:gap-3 pl-[31%] pr-[5.5%] pb-[5.5%]">
              <div className="flex items-start justify-between gap-2 pl-[16%]">
                <div className="min-w-0">
                  <div className="inline-flex items-center gap-1.5 text-xs font-medium opacity-85">
                    <span
                      className="w-1.5 h-1.5 rounded-full shrink-0"
                      style={{ backgroundColor: 'var(--accent-ink)' }}
                    />
                    <span className="truncate">
                      {isLive ? t.productLive : t.productCached}
                    </span>
                  </div>
                  <div className="font-display font-extrabold text-xl xl:text-[1.75rem] leading-tight mt-0.5 tabular-nums">
                    {release.tag_name}
                  </div>
                  <div className="text-xs font-medium opacity-85 tabular-nums">
                    {formatBytes(setupAsset.size)} · 64 bits
                  </div>
                </div>
                <img
                  src="./media/logo.png"
                  alt=""
                  className="w-7 h-7 xl:w-8 xl:h-8 rounded-lg border border-black/15 shrink-0 mt-0.5"
                />
              </div>

              <div className="space-y-1.5 xl:space-y-2">
                <div className="flex items-center gap-1.5 text-xs font-medium opacity-90 pl-[4%]">
                  <ShieldCheck className="w-3.5 h-3.5 shrink-0" strokeWidth={2} />
                  <span className="truncate">{t.productVerified}</span>
                </div>
                <div className="flex items-center gap-1.5 xl:gap-2">
                  <a
                    href={setupAsset.browser_download_url}
                    className="flex-1 inline-flex items-center justify-center gap-1.5 px-2.5 xl:px-3 py-2 rounded-full text-xs font-semibold bg-[#0B0C0E] text-[#F5F4F0] hover:bg-[#191C24] transition-colors whitespace-nowrap"
                  >
                    <ArrowDownToLine className="w-3.5 h-3.5 shrink-0" strokeWidth={2.2} />
                    <span>{t.productSetup}</span>
                  </a>
                  <a
                    href={portableAsset.browser_download_url}
                    className="inline-flex items-center justify-center gap-1 px-2.5 xl:px-3 py-2 rounded-full text-xs font-semibold border border-current/30 hover:bg-black/10 transition-colors whitespace-nowrap"
                    title={portableAsset.name}
                  >
                    <Package className="w-3.5 h-3.5 shrink-0" strokeWidth={2} />
                    <span>{t.productPortable}</span>
                  </a>
                </div>
              </div>
            </div>
          </div>

          <svg
            viewBox="0 0 1200 650"
            className="absolute inset-0 w-full h-full pointer-events-none z-10"
            aria-hidden="true"
          >
            <path d={paths.titleSvg} fill="none" stroke="var(--border-subtle)" strokeWidth="1.25" />
            <path d={paths.topImgSvg} fill="none" stroke="var(--border-strong)" strokeWidth="1.25" />
            <path d={paths.bottomImgSvg} fill="none" stroke="var(--border-subtle)" strokeWidth="1.25" />
            <path d={paths.productSvg} fill="none" stroke="var(--border-strong)" strokeWidth="1.25" />
          </svg>
        </div>

        {/* MOBILE / TABLET RESPONSIVE STACK (< lg) */}
        <div className="lg:hidden grid grid-cols-1 sm:grid-cols-2 gap-3.5">
          <div
            className="sm:col-span-2 rounded-3xl p-6 space-y-5 border border-[var(--border-subtle)]"
            style={{
              backgroundColor: 'var(--surface-hero-title)',
              color: 'var(--hero-title-ink)',
            }}
          >
            <h1 className="font-display font-bold text-3xl sm:text-4xl leading-[1.03] tracking-[-0.03em]">
              {t.title}
            </h1>
            <div className="flex flex-col sm:flex-row items-start sm:items-center gap-3.5">
              <div
                className="rounded-2xl text-[#F4F1E8] px-3 py-2.5 flex items-center gap-2.5 shrink-0"
                style={{ backgroundColor: 'var(--surface-hero-image-a)' }}
              >
                <img src="./media/logo.png" alt="LoomDesktop" className="w-9 h-9 rounded-lg" />
                <div>
                  <div
                    className="font-mono text-xs font-semibold tabular-nums"
                    style={{ color: 'var(--accent)' }}
                  >
                    {t.thumbValue}
                  </div>
                  <div className="text-xs text-white/75">{t.thumbSub}</div>
                </div>
              </div>
              <p className="text-sm leading-relaxed" style={{ color: 'var(--hero-title-muted)' }}>
                {t.description}
              </p>
            </div>
            <div className="flex flex-wrap gap-2.5">
              <a
                href={setupAsset.browser_download_url}
                className="inline-flex items-center gap-2 px-5 py-2.5 rounded-full text-sm font-semibold"
                style={{
                  backgroundColor: 'var(--hero-cta-bg)',
                  color: 'var(--hero-cta-ink)',
                }}
              >
                <ArrowDownToLine className="w-4 h-4" />
                <span>{t.btnPrimary}</span>
              </a>
              <a
                href="#presets"
                className="inline-flex items-center gap-1.5 px-4 py-2.5 rounded-full text-sm font-medium"
                style={{ border: '1px solid var(--hero-title-border)' }}
              >
                <span>{t.btnSecondary}</span>
                <ArrowDown className="w-3.5 h-3.5" />
              </a>
            </div>
          </div>

          <div className="rounded-3xl overflow-hidden border border-[var(--border-subtle)] bg-[#0E1016] flex flex-col">
            <div className="aspect-[16/9] overflow-hidden bg-black">
              <img
                src={activeSurface.src}
                alt={`LoomDesktop ${activeSurface.label}`}
                className="w-full h-full object-contain"
              />
            </div>
            <div
              className="p-2.5 flex flex-wrap gap-1.5 border-t border-white/10"
              style={{ backgroundColor: 'var(--bg-band)' }}
            >
              {t.surfaceTabs.map((tab) => (
                <button
                  key={tab.id}
                  type="button"
                  onClick={() => setSurfaceId(tab.id)}
                  className={`px-3 py-1 rounded-full text-xs ${
                    tab.id === activeSurface.id
                      ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                      : 'text-white/80 bg-white/8'
                  }`}
                >
                  {tab.label}
                </button>
              ))}
            </div>
          </div>

          <div
            className="rounded-3xl p-5 flex flex-col justify-between gap-4"
            style={{
              backgroundColor: 'var(--accent)',
              color: 'var(--accent-ink)',
            }}
          >
            <div className="flex items-start justify-between">
              <div>
                <div className="text-xs font-semibold opacity-85">
                  {isLive ? t.productLive : t.productCached}
                </div>
                <div className="font-display font-extrabold text-2xl mt-0.5 tabular-nums">
                  {release.tag_name}
                </div>
                <div className="text-xs opacity-85 tabular-nums">
                  {formatBytes(setupAsset.size)} · {t.productVerified}
                </div>
              </div>
              <ShieldCheck className="w-5 h-5" />
            </div>
            <div className="flex gap-2">
              <a
                href={setupAsset.browser_download_url}
                className="flex-1 inline-flex items-center justify-center gap-1.5 px-4 py-2.5 rounded-full text-xs font-semibold bg-[#0B0C0E] text-[#F5F4F0]"
              >
                <ArrowDownToLine className="w-3.5 h-3.5" />
                <span>{t.productSetup}</span>
              </a>
              <a
                href={portableAsset.browser_download_url}
                className="inline-flex items-center justify-center gap-1.5 px-4 py-2.5 rounded-full text-xs font-semibold border border-current/30"
              >
                <Package className="w-3.5 h-3.5" />
                <span>{t.productPortable}</span>
              </a>
            </div>
          </div>

          <div
            className="sm:col-span-2 rounded-3xl p-4 text-[#F4F1E8] border border-[var(--border-subtle)] space-y-3.5"
            style={{ backgroundColor: 'var(--bg-band)' }}
          >
            <div className="flex flex-wrap items-center justify-between gap-2.5">
              <div className="flex items-center gap-1">
                {t.sandbox.styles.map((st) => {
                  const active = barStyle === st.id;
                  return (
                    <button
                      key={st.id}
                      type="button"
                      onClick={() => handleBarStyle(st.id as BarStyle, st.label)}
                      className={`px-2.5 py-1 rounded-full text-xs ${
                        active
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                          : 'bg-white/8 text-white/85'
                      }`}
                    >
                      {st.label}
                    </button>
                  );
                })}
              </div>
              <div className="flex items-center gap-2">
                {HCT_SEEDS.map((s) => (
                  <button
                    key={s.id}
                    type="button"
                    onClick={() =>
                      handleSeedPick(s.id, lang === 'es' ? s.labelEs : s.labelEn)
                    }
                    aria-label={lang === 'es' ? s.labelEs : s.labelEn}
                    className={`w-5 h-5 rounded-full border-2 ${
                      seed === s.id
                        ? 'ring-2 ring-white ring-offset-2 ring-offset-[#0B1A14]'
                        : ''
                    }`}
                    style={{
                      background: `linear-gradient(135deg, ${s.ringBg} 38%, ${s.swatch} 38%)`,
                      borderColor: s.swatch,
                    }}
                  />
                ))}
              </div>
            </div>

            {renderLiveBar(true)}

            <div className="flex items-center justify-center">
              <div className="inline-flex items-center gap-2 px-3 py-1 rounded-full bg-black border border-white/15 text-xs text-white/90">
                <span
                  className="w-1.5 h-1.5 rounded-full shrink-0"
                  style={{ backgroundColor: 'var(--accent)' }}
                />
                <span>{osdMessage ?? t.sandbox.mobileHint}</span>
              </div>
            </div>

            <div className="flex items-center justify-center">{renderDock()}</div>
          </div>
        </div>
      </div>
    </section>
  );
}
