import { useEffect, useRef, useState } from 'react';
import {
  ArrowDownToLine,
  ChevronDown,
  Globe,
  Layers,
  Menu,
  Search,
  Sparkles,
  Sun,
  X,
} from 'lucide-react';
import {
  BarLayout,
  COPY,
  HCT_SEEDS,
  HctSeed,
  Lang,
  SECTION_WAYPOINTS,
  ThemePreset,
} from '../data/content';

interface LoomBarNavProps {
  lang: Lang;
  onToggleLang: () => void;
  theme: ThemePreset;
  onChangeTheme: (t: ThemePreset) => void;
  seed: HctSeed;
  onChangeSeed: (s: HctSeed) => void;
  barLayout: BarLayout;
  onChangeBarLayout: (b: BarLayout) => void;
  activeSection: string;
  onOpenSpotlight: () => void;
  version: string;
  downloadUrl: string;
}

function formatBarClock(date: Date, lang: Lang): string {
  const time = new Intl.DateTimeFormat(lang === 'es' ? 'es-ES' : 'en-US', {
    hour: '2-digit',
    minute: '2-digit',
    hour12: false,
  }).format(date);
  const day = new Intl.DateTimeFormat(lang === 'es' ? 'es-ES' : 'en-US', {
    weekday: 'short',
    day: '2-digit',
    month: '2-digit',
  }).format(date);
  return `${time} · ${day}`;
}

export function LoomBarNav({
  lang,
  onToggleLang,
  theme,
  onChangeTheme,
  seed,
  onChangeSeed,
  barLayout,
  onChangeBarLayout,
  activeSection,
  onOpenSpotlight,
  version,
  downloadUrl,
}: LoomBarNavProps) {
  const [hubOpen, setHubOpen] = useState(false);
  const [mobileOpen, setMobileOpen] = useState(false);
  const [now, setNow] = useState<Date>(() => new Date());
  const hubRef = useRef<HTMLDivElement>(null);
  const t = COPY[lang];

  useEffect(() => {
    const id = window.setInterval(() => setNow(new Date()), 30000);
    return () => window.clearInterval(id);
  }, []);

  useEffect(() => {
    if (!hubOpen) return;
    function onClickOutside(e: MouseEvent) {
      if (hubRef.current && !hubRef.current.contains(e.target as Node)) {
        setHubOpen(false);
      }
    }
    function onKey(e: KeyboardEvent) {
      if (e.key === 'Escape') setHubOpen(false);
    }
    document.addEventListener('mousedown', onClickOutside);
    window.addEventListener('keydown', onKey);
    return () => {
      document.removeEventListener('mousedown', onClickOutside);
      window.removeEventListener('keydown', onKey);
    };
  }, [hubOpen]);

  const activeWaypoint =
    SECTION_WAYPOINTS.find((w) => w.id === activeSection) ?? SECTION_WAYPOINTS[0];

  const themeOptions: { id: ThemePreset; label: string; icon: typeof Sparkles }[] = [
    { id: 'forest-gold', label: t.themes['forest-gold'], icon: Sparkles },
    { id: 'glass-dark', label: t.themes['glass-dark'], icon: Layers },
    { id: 'm3e-light', label: t.themes['m3e-light'], icon: Sun },
  ];

  const isContinuous = barLayout === 'continuous';
  const isFloating = barLayout === 'floating';

  const headerPadding = isContinuous ? 'pt-0 pb-0 px-0' : 'pt-2.5 pb-2 px-3 sm:px-6 lg:px-8';

  const innerContent = (
    <>
      {/* LEFT ISLAND: Loom Emblem + Active Section (mirrors ii_bar active window module) */}
      <div
        className={`flex items-center gap-2.5 shrink-0 ${
          barLayout === 'pills' ? 'loom-island px-3.5 py-1.5 rounded-full' : ''
        }`}
      >
        <a href="#inicio" className="inline-flex items-center gap-2">
          <img
            src="./media/logo.png"
            alt="LoomDesktop"
            className="w-6 h-6 rounded-md object-cover"
          />
          <span className="font-display font-bold text-sm text-[var(--text-primary)] tracking-tight">
            LoomDesktop
          </span>
        </a>
        <span className="hidden xl:inline-block w-px h-3.5 bg-[var(--border-subtle)]" aria-hidden="true" />
        <span className="hidden xl:inline-block text-xs text-[var(--accent)] font-medium">
          {lang === 'es' ? activeWaypoint.labelEs : activeWaypoint.labelEn}
        </span>
      </div>

      {/* CENTER ISLAND: Navigation Links + Workspace Dots + Web Spotlight Trigger */}
      <div
        className={`hidden lg:flex items-center gap-1.5 ${
          barLayout === 'pills' ? 'loom-island px-2.5 py-1.5 rounded-full' : ''
        }`}
      >
        <nav aria-label="Navegación principal" className="flex items-center gap-0.5">
          {SECTION_WAYPOINTS.slice(1).map((wp) => {
            const isCurrent = wp.id === activeSection;
            return (
              <a
                key={wp.id}
                href={`#${wp.id}`}
                className={`px-2.5 xl:px-3 py-1 rounded-full text-xs font-medium transition-colors whitespace-nowrap ${
                  isCurrent
                    ? 'bg-[var(--accent-surface)] text-[var(--accent)] font-semibold'
                    : 'text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)]/50'
                }`}
              >
                {lang === 'es' ? wp.labelEs : wp.labelEn}
              </a>
            );
          })}
        </nav>

        <span className="w-px h-3.5 bg-[var(--border-subtle)] mx-1" aria-hidden="true" />

        {/* Real Loom-style Workspace Indicator Dots */}
        <div
          className="hidden xl:flex items-center gap-1 px-1"
          aria-label="Indicador de secciones"
        >
          {SECTION_WAYPOINTS.map((wp) => {
            const isCurrent = wp.id === activeSection;
            return (
              <a
                key={wp.id}
                href={`#${wp.id}`}
                title={lang === 'es' ? wp.labelEs : wp.labelEn}
                aria-label={lang === 'es' ? wp.labelEs : wp.labelEn}
                className={`h-1.5 rounded-full transition-all duration-300 ${
                  isCurrent ? 'w-5 bg-[var(--accent)]' : 'w-1.5 bg-[var(--text-muted)]/45 hover:bg-[var(--text-secondary)]'
                }`}
              />
            );
          })}
        </div>

        <span className="hidden xl:inline-block w-px h-3.5 bg-[var(--border-subtle)] mx-1" aria-hidden="true" />

        {/* Live Web Spotlight button */}
        <button
          type="button"
          onClick={onOpenSpotlight}
          className="inline-flex items-center gap-1.5 px-2.5 py-1 rounded-full text-xs text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors cursor-pointer"
          title="Abrir Loom Spotlight (Ctrl+K)"
        >
          <Search className="w-3.5 h-3.5 text-[var(--accent)]" strokeWidth={2} />
          <span className="font-mono text-[11px] opacity-85">{t.bar.searchHint}</span>
        </button>
      </div>

      {/* RIGHT ISLAND: Live Clock (opens Web TopHub) + Download CTA */}
      <div className="flex items-center gap-2 shrink-0">
        {/* Desktop Clock / Hub Trigger */}
        <div
          className={`hidden lg:flex items-center gap-1.5 ${
            barLayout === 'pills' ? 'loom-island pl-3 pr-1.5 py-1 rounded-full' : ''
          }`}
        >
          <button
            type="button"
            onClick={() => setHubOpen((v) => !v)}
            aria-expanded={hubOpen}
            className="inline-flex items-center gap-1.5 px-2 py-1 rounded-full text-xs font-mono text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors cursor-pointer tabular-nums"
            title={t.bar.hubTitle}
          >
            <span>{formatBarClock(now, lang)}</span>
            <ChevronDown
              className={`w-3.5 h-3.5 text-[var(--accent)] transition-transform duration-200 ${
                hubOpen ? 'rotate-180' : ''
              }`}
            />
          </button>

          <a
            href="#descarga"
            className="glass-glint inline-flex items-center gap-1.5 px-3.5 py-1.5 rounded-full text-xs font-semibold bg-[var(--accent)] text-[var(--accent-ink)] hover:bg-[var(--accent-strong)] transition-colors whitespace-nowrap"
          >
            <ArrowDownToLine className="w-3.5 h-3.5 shrink-0" strokeWidth={2.2} />
            <span>{t.bar.cta}</span>
          </a>
        </div>

        {/* Mobile bar actions */}
        <div className="flex lg:hidden items-center gap-1.5">
          <button
            type="button"
            onClick={onOpenSpotlight}
            aria-label="Abrir buscador"
            className="loom-island p-2 rounded-full text-[var(--accent)]"
          >
            <Search className="w-4 h-4" />
          </button>
          <a
            href="#descarga"
            className="glass-glint inline-flex items-center gap-1.5 px-3 py-1.5 rounded-full text-xs font-semibold bg-[var(--accent)] text-[var(--accent-ink)] whitespace-nowrap"
          >
            <ArrowDownToLine className="w-3.5 h-3.5" strokeWidth={2.2} />
            <span>{t.bar.cta}</span>
          </a>
          <button
            type="button"
            onClick={() => setMobileOpen((v) => !v)}
            aria-expanded={mobileOpen}
            aria-label="Menú"
            className="loom-island p-2 rounded-full text-[var(--text-primary)]"
          >
            {mobileOpen ? <X className="w-4 h-4" /> : <Menu className="w-4 h-4" />}
          </button>
        </div>
      </div>
    </>
  );

  return (
    <header ref={hubRef} className={`sticky top-0 z-40 transition-all duration-200 ${headerPadding}`}>
      <div
        className={`${
          isContinuous
            ? 'w-full px-4 sm:px-6 lg:px-8 py-2 bg-[var(--surface-glass-strong)] backdrop-blur-xl hairline-b flex items-center justify-between gap-3'
            : isFloating
            ? 'max-w-[1440px] mx-auto loom-island rounded-full px-4 py-1.5 flex items-center justify-between gap-3'
            : 'max-w-[1440px] mx-auto flex items-center justify-between gap-2.5'
        }`}
      >
        {innerContent}
      </div>

      {/* LIVE DROP-DOWN WEB TOPHUB (triggered by clicking the ii_bar clock!) */}
      {hubOpen && (
        <div className="hidden lg:block max-w-[1440px] mx-auto relative">
          <div className="absolute right-0 mt-2.5 w-[390px] glass-panel-strong rounded-3xl p-5 space-y-5 shadow-2xl">
            <div className="flex items-center justify-between">
              <div className="flex items-center gap-2.5">
                <img src="./media/logo.png" alt="" className="w-7 h-7 rounded-lg" />
                <div>
                  <div className="font-display font-bold text-sm text-[var(--text-primary)]">
                    {t.bar.hubTitle}
                  </div>
                  <div className="font-mono text-[11px] text-[var(--accent)] tabular-nums">
                    LoomDesktop {version}
                  </div>
                </div>
              </div>
              <button
                type="button"
                onClick={onToggleLang}
                className="inline-flex items-center gap-1 px-2.5 py-1 rounded-full text-xs font-mono border border-[var(--border-subtle)] text-[var(--text-secondary)] hover:text-[var(--text-primary)] cursor-pointer"
              >
                <Globe className="w-3.5 h-3.5" />
                <span>{lang.toUpperCase()}</span>
              </button>
            </div>

            {/* Live Color Palette Swatches */}
            <div className="space-y-2">
              <div className="text-xs font-medium text-[var(--text-secondary)]">
                {t.bar.hubPalette}
              </div>
              <div className="flex flex-wrap gap-2">
                {HCT_SEEDS.map((s) => {
                  const selected = seed === s.id && theme !== 'm3e-light';
                  return (
                    <button
                      key={s.id}
                      type="button"
                      onClick={() => {
                        onChangeTheme(s.id === 'loom-indigo' ? 'glass-dark' : 'forest-gold');
                        onChangeSeed(s.id);
                      }}
                      className={`inline-flex items-center gap-2 px-2.5 py-1.5 rounded-full text-xs transition-colors cursor-pointer border ${
                        selected
                          ? 'border-[var(--accent)] bg-[var(--accent-surface)] text-[var(--text-primary)] font-semibold'
                          : 'border-[var(--border-subtle)] text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                      }`}
                    >
                      <span
                        className="w-3.5 h-3.5 rounded-full border border-white/30"
                        style={{
                          background: `linear-gradient(135deg, ${s.ringBg} 40%, ${s.swatch} 40%)`,
                        }}
                      />
                      <span>{lang === 'es' ? s.labelEs : s.labelEn}</span>
                    </button>
                  );
                })}
              </div>
            </div>

            {/* Atmosphere Mode */}
            <div className="space-y-2">
              <div className="text-xs font-medium text-[var(--text-secondary)]">
                {t.bar.hubMode}
              </div>
              <div className="grid grid-cols-3 gap-1.5">
                {themeOptions.map((opt) => {
                  const Icon = opt.icon;
                  const active = theme === opt.id;
                  return (
                    <button
                      key={opt.id}
                      type="button"
                      onClick={() => onChangeTheme(opt.id)}
                      className={`inline-flex items-center justify-center gap-1.5 py-1.5 rounded-xl text-xs font-medium transition-colors cursor-pointer ${
                        active
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                          : 'bg-[var(--bg)]/60 text-[var(--text-secondary)] border border-[var(--border-subtle)] hover:text-[var(--text-primary)]'
                      }`}
                    >
                      <Icon className="w-3.5 h-3.5" />
                      <span>{opt.label}</span>
                    </button>
                  );
                })}
              </div>
            </div>

            {/* Live ii_bar Style Switcher */}
            <div className="space-y-2">
              <div className="text-xs font-medium text-[var(--text-secondary)]">
                {t.bar.hubBarStyle}
              </div>
              <div className="grid grid-cols-3 gap-1.5">
                {t.bar.hubBarStyles.map((st) => {
                  const active = barLayout === st.id;
                  return (
                    <button
                      key={st.id}
                      type="button"
                      onClick={() => onChangeBarLayout(st.id as BarLayout)}
                      className={`py-1.5 rounded-xl text-xs font-medium transition-colors cursor-pointer ${
                        active
                          ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                          : 'bg-[var(--bg)]/60 text-[var(--text-secondary)] border border-[var(--border-subtle)] hover:text-[var(--text-primary)]'
                      }`}
                    >
                      {st.label}
                    </button>
                  );
                })}
              </div>
            </div>

            <a
              href={downloadUrl}
              className="glass-glint w-full inline-flex items-center justify-center gap-2 py-2.5 rounded-2xl text-xs font-semibold bg-[var(--accent)] text-[var(--accent-ink)] hover:bg-[var(--accent-strong)] transition-colors"
            >
              <ArrowDownToLine className="w-4 h-4" strokeWidth={2.2} />
              <span>
                {lang === 'es' ? `Descargar Instalador (${version})` : `Download Installer (${version})`}
              </span>
            </a>
          </div>
        </div>
      )}

      {/* Mobile Drawer */}
      {mobileOpen && (
        <div className="lg:hidden mt-2.5 max-w-[1440px] mx-auto glass-panel-strong rounded-3xl p-4 space-y-4">
          <nav className="grid grid-cols-2 gap-1.5">
            {SECTION_WAYPOINTS.map((wp) => (
              <a
                key={wp.id}
                href={`#${wp.id}`}
                onClick={() => setMobileOpen(false)}
                className={`px-3 py-2 rounded-xl text-sm font-medium ${
                  wp.id === activeSection
                    ? 'bg-[var(--accent-surface)] text-[var(--accent)]'
                    : 'text-[var(--text-primary)]'
                }`}
              >
                {lang === 'es' ? wp.labelEs : wp.labelEn}
              </a>
            ))}
          </nav>

          <div className="pt-3 hairline-t flex flex-wrap items-center justify-between gap-2">
            <div className="flex items-center gap-2">
              {HCT_SEEDS.map((s) => (
                <button
                  key={s.id}
                  type="button"
                  onClick={() => {
                    onChangeTheme(s.id === 'loom-indigo' ? 'glass-dark' : 'forest-gold');
                    onChangeSeed(s.id);
                  }}
                  aria-label={lang === 'es' ? s.labelEs : s.labelEn}
                  className={`w-6 h-6 rounded-full border-2 ${
                    seed === s.id ? 'ring-2 ring-white ring-offset-2 ring-offset-[var(--bg)]' : ''
                  }`}
                  style={{
                    background: `linear-gradient(135deg, ${s.ringBg} 40%, ${s.swatch} 40%)`,
                    borderColor: s.swatch,
                  }}
                />
              ))}
            </div>
            <button
              type="button"
              onClick={onToggleLang}
              className="px-3 py-1 rounded-full text-xs font-mono border border-[var(--border-subtle)] text-[var(--text-secondary)]"
            >
              {lang.toUpperCase()}
            </button>
          </div>
        </div>
      )}
    </header>
  );
}
