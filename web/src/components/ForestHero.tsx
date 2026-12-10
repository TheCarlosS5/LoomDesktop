import { useRef, useState } from 'react';
import {
  ArrowDownToLine,
  Check,
  LayoutGrid,
  Monitor,
  Pause,
  Play,
  Search,
  SlidersHorizontal,
  SunMedium,
} from 'lucide-react';
import { COPY, HCT_SEEDS, HctSeed, Lang } from '../data/content';
import {
  formatBytes,
  GithubRelease,
  ReleaseAsset,
} from '../hooks/useGithubRelease';

interface ForestHeroProps {
  lang: Lang;
  seed: HctSeed;
  onChangeSeed: (seed: HctSeed) => void;
  onOpenSpotlight: () => void;
  release: GithubRelease;
  setupAsset: ReleaseAsset;
}

const SCENE_ICONS = {
  video: Play,
  desktop: Monitor,
  gold: SunMedium,
  hub: LayoutGrid,
  panel: SlidersHorizontal,
} as const;

export function ForestHero({
  lang,
  seed,
  onChangeSeed,
  onOpenSpotlight,
  release,
  setupAsset,
}: ForestHeroProps) {
  const t = COPY[lang].hero;
  const [sceneId, setSceneId] = useState<string>('video');
  const [bouncingId, setBouncingId] = useState<string | null>(null);
  const [isPlaying, setIsPlaying] = useState<boolean>(true);
  const [glintTick, setGlintTick] = useState<number>(0);
  const videoRef = useRef<HTMLVideoElement>(null);

  const activeScene = t.scenes.find((s) => s.id === sceneId) ?? t.scenes[0];

  function handleSelectScene(nextId: string, nextSeed: HctSeed) {
    setSceneId(nextId);
    setBouncingId(null);
    window.requestAnimationFrame(() => setBouncingId(nextId));
    setGlintTick((n) => n + 1);
    if (nextId === 'gold') {
      onChangeSeed('forest-gold');
    } else if (nextId === 'desktop' || nextId === 'video') {
      onChangeSeed(nextSeed);
    }
  }

  function handleTogglePlay() {
    const v = videoRef.current;
    if (!v) return;
    if (v.paused) {
      v.play().catch(() => {});
      setIsPlaying(true);
    } else {
      v.pause();
      setIsPlaying(false);
    }
  }

  function handlePointerGlass(e: React.PointerEvent<HTMLDivElement>) {
    const rect = e.currentTarget.getBoundingClientRect();
    const x = ((e.clientX - rect.left) / rect.width) * 100;
    const y = ((e.clientY - rect.top) / rect.height) * 100;
    e.currentTarget.style.setProperty('--mx', `${x.toFixed(1)}%`);
    e.currentTarget.style.setProperty('--my', `${y.toFixed(1)}%`);
  }

  return (
    <section
      id="inicio"
      className="relative isolate overflow-hidden pt-6 pb-16 sm:pt-10 sm:pb-24 hairline-b"
    >
      {/* Living Atmospheric Forest Backdrop (crossfades with active scene) */}
      <div aria-hidden="true" className="absolute inset-0 -z-10">
        <img
          key={activeScene.bg}
          src={activeScene.bg}
          alt=""
          className="w-full h-full object-cover scale-105 brightness-95 saturate-110 transition-opacity duration-700"
        />
        <div
          className="absolute inset-0"
          style={{
            background:
              'linear-gradient(180deg, var(--scrim-start) 0%, var(--scrim-mid) 52%, var(--scrim-end) 100%)',
          }}
        />
        <div
          className="absolute inset-0"
          style={{
            background:
              'radial-gradient(ellipse 62% 78% at 18% 45%, color-mix(in srgb, var(--bg) 56%, transparent) 0%, transparent 72%)',
          }}
        />
      </div>

      <div className="max-w-[1440px] mx-auto px-4 sm:px-6 lg:px-8">
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-8 xl:gap-12 items-center">
          {/* LEFT EDITORIAL COLUMN (no stark white box — pure frosted forest contrast) */}
          <div className="lg:col-span-5 space-y-6">
            <h1 className="hero-rise font-display font-bold text-4xl sm:text-5xl xl:text-[3.6rem] leading-[1.02] tracking-[-0.03em] text-[var(--text-primary)]">
              {t.titleLead}
              <br />
              <em className="italic font-semibold text-[var(--accent)]">
                {t.titleAccent}
              </em>
            </h1>

            <p className="hero-rise text-base sm:text-lg leading-relaxed text-[var(--text-secondary)] max-w-[44ch]">
              {t.description}
            </p>

            {/* Primary & Interactive Spotlight CTAs */}
            <div className="hero-rise flex flex-wrap items-center gap-2.5 pt-1">
              <a
                href={setupAsset.browser_download_url}
                className="glass-glint inline-flex items-center gap-2 px-5 py-3 rounded-full text-sm font-semibold bg-[var(--accent)] text-[var(--accent-ink)] hover:bg-[var(--accent-strong)] transition-colors shadow-lg whitespace-nowrap"
              >
                <ArrowDownToLine className="w-4 h-4 shrink-0" strokeWidth={2.2} />
                <span>
                  {t.btnPrimary} ({release.tag_name})
                </span>
              </a>

              <button
                type="button"
                onClick={onOpenSpotlight}
                className="glass-panel glass-glint inline-flex items-center gap-2 px-4 py-3 rounded-full text-sm font-medium text-[var(--text-primary)] hover:border-[var(--border-strong)] cursor-pointer whitespace-nowrap"
              >
                <Search className="w-4 h-4 text-[var(--accent)] shrink-0" strokeWidth={2} />
                <span>{t.btnSecondary}</span>
              </button>
            </div>

            {/* Honest quick reassurance list */}
            <ul className="hero-rise flex flex-wrap items-center gap-x-5 gap-y-2 pt-1 text-xs sm:text-sm text-[var(--text-secondary)]">
              {t.quickSpecs.map((spec) => (
                <li key={spec} className="inline-flex items-center gap-1.5">
                  <Check className="w-3.5 h-3.5 text-[var(--accent)]" strokeWidth={2.4} />
                  <span>{spec}</span>
                </li>
              ))}
            </ul>

            {/* Live Palette Switcher Pill Bar */}
            <div className="hero-rise glass-panel rounded-2xl p-3.5 flex flex-wrap items-center justify-between gap-3">
              <div className="text-xs font-medium text-[var(--text-secondary)]">
                {lang === 'es' ? 'Personaliza la paleta en vivo:' : 'Customize live palette:'}
              </div>
              <div className="flex items-center gap-2" role="group" aria-label="Paletas de color">
                {HCT_SEEDS.map((s) => {
                  const selected = seed === s.id;
                  return (
                    <button
                      key={s.id}
                      type="button"
                      onClick={() => {
                        onChangeSeed(s.id);
                        setGlintTick((n) => n + 1);
                      }}
                      title={lang === 'es' ? s.labelEs : s.labelEn}
                      aria-label={lang === 'es' ? s.labelEs : s.labelEn}
                      aria-pressed={selected}
                      className={`w-6 h-6 rounded-full border-2 transition-transform cursor-pointer ${
                        selected
                          ? 'scale-115 ring-2 ring-white ring-offset-2 ring-offset-[var(--bg)]'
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
          </div>

          {/* RIGHT INTERACTIVE REAL WINDOWS 11 FOREST MONITOR + LIVE DOCK */}
          <div className="lg:col-span-7 space-y-4">
            <div
              onPointerMove={handlePointerGlass}
              className="hero-rise glass-panel glass-reactive rounded-[26px] p-2.5 sm:p-3 shadow-2xl"
            >
              {glintTick > 0 && (
                <span
                  key={`hero-glint-${glintTick}`}
                  aria-hidden="true"
                  className="animate-glass-sweep pointer-events-none absolute inset-0 z-20"
                  style={{
                    background:
                      'linear-gradient(112deg, transparent 32%, var(--glass-sheen) 50%, transparent 68%)',
                  }}
                />
              )}

              {/* 16:9 Live Capture / Real Video Stage */}
              <div className="relative aspect-[16/9] w-full rounded-[18px] overflow-hidden bg-black border border-white/10">
                {activeScene.type === 'video' ? (
                  <>
                    <video
                      ref={videoRef}
                      src={activeScene.src}
                      poster={activeScene.poster}
                      autoPlay
                      loop
                      muted
                      playsInline
                      className="w-full h-full object-cover"
                    />
                    <button
                      type="button"
                      onClick={handleTogglePlay}
                      aria-label={isPlaying ? 'Pausar video' : 'Reproducir video'}
                      className="absolute bottom-3 right-3 inline-flex items-center gap-1.5 px-3 py-1.5 rounded-full bg-black/72 border border-white/20 text-white text-xs font-medium backdrop-blur-md hover:bg-black cursor-pointer"
                    >
                      {isPlaying ? (
                        <Pause className="w-3.5 h-3.5 text-[var(--accent)]" />
                      ) : (
                        <Play className="w-3.5 h-3.5 text-[var(--accent)]" />
                      )}
                      <span>{isPlaying ? 'En vivo' : 'Pausado'}</span>
                    </button>
                  </>
                ) : (
                  <img
                    key={activeScene.src}
                    src={activeScene.src}
                    alt={activeScene.label}
                    className="w-full h-full object-cover"
                  />
                )}
              </div>

              {/* Clean external caption bar inside the glass bezel */}
              <div className="pt-3 px-2 pb-1 flex flex-wrap items-center justify-between gap-2 text-xs">
                <div className="flex items-center gap-2 text-[var(--text-primary)] font-medium">
                  <span className="w-2 h-2 rounded-full bg-[var(--accent)]" />
                  <span>{activeScene.label}</span>
                  <span className="text-[var(--text-muted)] hidden sm:inline">
                    — {activeScene.sub}
                  </span>
                </div>
                <span className="font-mono text-[var(--text-muted)] tabular-nums">
                  {t.liveBadge} · {formatBytes(setupAsset.size)}
                </span>
              </div>
            </div>

            {/* FLOATING INTERACTIVE LOOM DOCK (switches real captures & video!) */}
            <div className="hero-rise flex items-center justify-center">
              <div
                role="tablist"
                aria-label="Escenas reales de LoomDesktop"
                className="loom-island inline-flex flex-wrap sm:flex-nowrap items-center justify-center gap-1 p-1.5 rounded-full"
              >
                {t.scenes.map((scene) => {
                  const Icon = SCENE_ICONS[scene.id as keyof typeof SCENE_ICONS] ?? Monitor;
                  const active = scene.id === activeScene.id;
                  const lifting = bouncingId === scene.id;
                  return (
                    <button
                      key={scene.id}
                      type="button"
                      role="tab"
                      aria-selected={active}
                      onClick={() => handleSelectScene(scene.id, scene.seed)}
                      className={`inline-flex items-center gap-1.5 px-3 py-1.5 rounded-full text-xs font-medium whitespace-nowrap transition-all duration-200 hover:-translate-y-0.5 cursor-pointer ${
                        lifting ? 'animate-dock-lift' : ''
                      } ${
                        active
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold shadow-sm'
                          : 'text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)]'
                      }`}
                    >
                      <Icon className="w-3.5 h-3.5 shrink-0" strokeWidth={2} />
                      <span>{scene.label}</span>
                    </button>
                  );
                })}
              </div>
            </div>
          </div>
        </div>
      </div>
    </section>
  );
}
