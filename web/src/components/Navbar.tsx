import { useEffect, useState } from 'react';
import {
  ArrowDownToLine,
  Globe,
  Layers,
  Menu,
  Sparkles,
  Sun,
  X,
} from 'lucide-react';
import { COPY, Lang, ThemePreset } from '../data/content';

interface NavbarProps {
  lang: Lang;
  onToggleLang: () => void;
  theme: ThemePreset;
  onChangeTheme: (t: ThemePreset) => void;
  version: string;
}

export function Navbar({
  lang,
  onToggleLang,
  theme,
  onChangeTheme,
  version,
}: NavbarProps) {
  const [mobileOpen, setMobileOpen] = useState(false);
  const [scrolled, setScrolled] = useState(false);
  const t = COPY[lang];

  useEffect(() => {
    function onScroll() {
      setScrolled(window.scrollY > 18);
    }
    onScroll();
    window.addEventListener('scroll', onScroll, { passive: true });
    return () => window.removeEventListener('scroll', onScroll);
  }, []);

  const navItems = [
    { href: '#presets', label: t.nav.compare },
    { href: '#experiencia', label: t.nav.experience },
    { href: '#galeria', label: t.nav.gallery },
    { href: '#faq', label: t.nav.faq },
    { href: '#descarga', label: t.nav.download },
  ];

  const themeOptions: { id: ThemePreset; label: string; icon: typeof Sparkles }[] = [
    { id: 'forest-gold', label: t.themes['forest-gold'], icon: Sparkles },
    { id: 'glass-dark', label: t.themes['glass-dark'], icon: Layers },
    { id: 'm3e-light', label: t.themes['m3e-light'], icon: Sun },
  ];

  return (
    <header
      className={`sticky top-0 z-40 px-4 sm:px-6 lg:px-8 transition-all duration-300 ${
        scrolled ? 'pt-2.5 pb-2' : 'pt-4 pb-2.5'
      }`}
    >
      <div className="max-w-[1440px] mx-auto flex items-center justify-between gap-3">
        {/* Left: Brand Capsule */}
        <a
          href="#"
          className={`pill-chrome inline-flex items-center gap-2 sm:gap-2.5 px-3 sm:px-4 py-1.5 sm:py-2 rounded-full transition-all duration-200 hover:border-[var(--border-strong)] shrink-0 ${
            scrolled ? 'border-[var(--border-strong)]' : ''
          }`}
        >
          <img
            src="./media/logo.png"
            alt="LoomDesktop"
            className="w-6 h-6 sm:w-7 sm:h-7 rounded-lg object-cover"
          />
          <span className="font-display font-bold tracking-tight text-sm sm:text-base text-[var(--text-primary)]">
            LoomDesktop
          </span>
          <span className="hidden xl:inline-flex items-center font-mono text-xs font-medium px-2 py-0.5 rounded-full bg-[var(--accent-surface)] text-[var(--accent)] tabular-nums">
            {version}
          </span>
        </a>

        {/* Center: Clean Floating Glass Navigation */}
        <nav
          aria-label="Navegación principal"
          className={`hidden lg:flex pill-chrome items-center gap-0.5 xl:gap-1 px-1.5 xl:px-2 py-1.5 rounded-full transition-all duration-200 ${
            scrolled ? 'border-[var(--border-strong)]' : ''
          }`}
        >
          {navItems.map((item) => (
            <a
              key={item.href}
              href={item.href}
              className="px-2.5 xl:px-3.5 py-1.5 rounded-full text-xs xl:text-sm font-medium whitespace-nowrap text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors duration-150"
            >
              {item.label}
            </a>
          ))}
        </nav>

        {/* Right: Compact Theme/Lang Glass Controls + Primary Gold CTA */}
        <div className="hidden lg:flex items-center gap-2 xl:gap-2.5 shrink-0">
          <div className="pill-chrome flex items-center gap-0.5 xl:gap-1 p-1 rounded-full">
            <div
              role="group"
              aria-label="Estilo visual"
              className="flex items-center gap-0.5"
            >
              {themeOptions.map((opt) => {
                const Icon = opt.icon;
                const active = theme === opt.id;
                return (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => onChangeTheme(opt.id)}
                    aria-pressed={active}
                    aria-label={opt.label}
                    title={opt.label}
                    className={`inline-flex items-center justify-center gap-1.5 h-8 rounded-full text-xs font-medium transition-all duration-200 cursor-pointer ${
                      active
                        ? 'px-2.5 xl:px-3 bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                        : 'w-8 text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)]'
                    }`}
                  >
                    <Icon className="w-3.5 h-3.5 shrink-0" strokeWidth={1.85} />
                    {active && <span className="whitespace-nowrap">{opt.label}</span>}
                  </button>
                );
              })}
            </div>

            <span className="w-px h-4 bg-[var(--border-subtle)] mx-0.5" aria-hidden="true" />

            <button
              type="button"
              onClick={onToggleLang}
              className="inline-flex items-center gap-1 px-2 xl:px-2.5 h-8 rounded-full text-xs font-mono font-medium whitespace-nowrap text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors cursor-pointer"
              aria-label="Cambiar idioma"
              title="ES / EN"
            >
              <Globe className="w-3.5 h-3.5 shrink-0" strokeWidth={1.8} />
              <span>{lang.toUpperCase()}</span>
            </button>
          </div>

          <a
            href="#descarga"
            className="glass-glint inline-flex items-center gap-1.5 xl:gap-2 px-4 xl:px-5 py-2 xl:py-2.5 rounded-full text-xs xl:text-sm font-semibold whitespace-nowrap bg-[var(--accent)] text-[var(--accent-ink)] hover:bg-[var(--accent-strong)] transition-colors duration-150 shrink-0 shadow-sm"
          >
            <ArrowDownToLine className="w-3.5 h-3.5 xl:w-4 xl:h-4 shrink-0" strokeWidth={2.2} />
            <span>{t.nav.cta}</span>
          </a>
        </div>

        {/* Mobile controls */}
        <div className="flex lg:hidden items-center gap-1.5 shrink-0">
          <button
            type="button"
            onClick={onToggleLang}
            className="pill-chrome px-2.5 py-1.5 rounded-full text-xs font-mono font-medium text-[var(--text-secondary)]"
            aria-label="Cambiar idioma"
          >
            {lang.toUpperCase()}
          </button>
          <a
            href="#descarga"
            className="glass-glint inline-flex items-center gap-1.5 px-3 py-1.5 rounded-full text-xs font-semibold whitespace-nowrap bg-[var(--accent)] text-[var(--accent-ink)]"
          >
            <ArrowDownToLine className="w-3.5 h-3.5 shrink-0" strokeWidth={2} />
            <span>{t.nav.download}</span>
          </a>
          <button
            type="button"
            onClick={() => setMobileOpen((v) => !v)}
            className="pill-chrome p-2 rounded-full text-[var(--text-primary)]"
            aria-expanded={mobileOpen}
            aria-label="Abrir menú"
          >
            {mobileOpen ? <X className="w-4 h-4" /> : <Menu className="w-4 h-4" />}
          </button>
        </div>
      </div>

      {/* Mobile Drawer */}
      {mobileOpen && (
        <div className="lg:hidden mt-2.5 max-w-[1440px] mx-auto pill-chrome rounded-2xl p-4 space-y-3">
          <nav className="flex flex-col gap-0.5">
            {navItems.map((item) => (
              <a
                key={item.href}
                href={item.href}
                onClick={() => setMobileOpen(false)}
                className="px-3 py-2.5 rounded-xl text-base font-medium text-[var(--text-primary)] hover:bg-[var(--accent-surface)]"
              >
                {item.label}
              </a>
            ))}
          </nav>
          <div className="pt-3 hairline-t flex flex-wrap gap-2">
            {themeOptions.map((opt) => {
              const Icon = opt.icon;
              const active = theme === opt.id;
              return (
                <button
                  key={opt.id}
                  type="button"
                  onClick={() => onChangeTheme(opt.id)}
                  className={`inline-flex items-center gap-1.5 px-3.5 py-2 rounded-full text-xs font-medium ${
                    active
                      ? 'bg-[var(--accent)] text-[var(--accent-ink)] font-semibold'
                      : 'bg-[var(--bg)] text-[var(--text-secondary)] border border-[var(--border-subtle)]'
                  }`}
                >
                  <Icon className="w-3.5 h-3.5" />
                  <span>{opt.label}</span>
                </button>
              );
            })}
          </div>
        </div>
      )}
    </header>
  );
}
