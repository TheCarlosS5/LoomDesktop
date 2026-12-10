import { useState } from 'react';
import { ArrowDownToLine, Globe, Layers, Menu, Sparkles, Sun, X } from 'lucide-react';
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
  const t = COPY[lang];

  const navItems = [
    { href: '#presets', label: t.nav.compare },
    { href: '#arquitectura', label: t.nav.subsystems },
    { href: '#galeria', label: t.nav.gallery },
    { href: '#atajos', label: t.nav.shortcuts },
    { href: '#descarga', label: t.nav.download },
  ];

  const themeOptions: { id: ThemePreset; label: string; icon: typeof Sparkles }[] = [
    { id: 'm3e-dark', label: t.themes['m3e-dark'], icon: Sparkles },
    { id: 'glass-dark', label: t.themes['glass-dark'], icon: Layers },
    { id: 'm3e-light', label: t.themes['m3e-light'], icon: Sun },
  ];

  return (
    <header className="sticky top-0 z-40 pt-3.5 pb-2 px-4 sm:px-6 lg:px-8">
      <div className="max-w-[1220px] mx-auto flex items-center justify-between gap-3">
        {/* Top-Left Logo Capsule */}
        <a
          href="#"
          className="pill-chrome inline-flex items-center gap-2.5 px-3.5 py-2 rounded-full transition-colors hover:border-[var(--border-strong)]"
        >
          <img
            src="./media/logo.png"
            alt="LoomDesktop"
            className="w-6 h-6 rounded-md object-cover"
          />
          <span className="font-display font-bold tracking-tight text-sm text-[var(--text-primary)]">
            LoomDesktop
          </span>
          <span className="hidden sm:inline-flex items-center font-mono text-[11px] font-medium px-2 py-0.5 rounded-full bg-[var(--accent-surface)] text-[var(--accent)] tabular-nums">
            {version}
          </span>
        </a>

        {/* Top-Right Navigation Capsule + CTA Capsule */}
        <div className="hidden lg:flex items-center gap-2 shrink-0">
          <nav
            aria-label="Navegación principal"
            className="pill-chrome flex items-center gap-0.5 px-1.5 xl:px-2 py-1.5 rounded-full"
          >
            {navItems.map((item) => (
              <a
                key={item.href}
                href={item.href}
                className="px-2 xl:px-3 py-1.5 rounded-full text-xs xl:text-[13px] font-medium whitespace-nowrap text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors duration-150"
              >
                {item.label}
              </a>
            ))}

            <span className="w-px h-4 bg-[var(--border-subtle)] mx-1" aria-hidden="true" />

            <div
              role="group"
              aria-label="Preset visual"
              className="flex items-center gap-0.5 bg-[var(--bg)]/70 p-0.5 rounded-full border border-[var(--border-subtle)]"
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
                    className={`inline-flex items-center gap-1 px-2 xl:px-2.5 py-1 rounded-full text-[11px] xl:text-xs font-medium whitespace-nowrap transition-colors duration-150 cursor-pointer ${
                      active
                        ? 'bg-[var(--accent)] text-[var(--accent-ink)]'
                        : 'text-[var(--text-secondary)] hover:text-[var(--text-primary)]'
                    }`}
                  >
                    <Icon className="w-3 h-3 shrink-0" strokeWidth={1.75} />
                    <span>{opt.id === 'glass-dark' ? 'Glass' : opt.label}</span>
                  </button>
                );
              })}
            </div>

            <button
              type="button"
              onClick={onToggleLang}
              className="inline-flex items-center gap-1 ml-0.5 px-2 py-1 rounded-full text-[11px] xl:text-xs font-mono font-medium whitespace-nowrap text-[var(--text-secondary)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] transition-colors cursor-pointer"
              aria-label="Cambiar idioma"
            >
              <Globe className="w-3.5 h-3.5 shrink-0" strokeWidth={1.75} />
              <span>{lang.toUpperCase()}</span>
            </button>
          </nav>

          <a
            href="#descarga"
            className="inline-flex items-center gap-1.5 px-4 xl:px-5 py-2.5 rounded-full text-xs xl:text-[13px] font-semibold whitespace-nowrap bg-[var(--accent)] text-[var(--accent-ink)] hover:bg-[var(--accent-strong)] transition-colors duration-150 shrink-0"
          >
            <ArrowDownToLine className="w-3.5 h-3.5 shrink-0" strokeWidth={2.2} />
            <span>{t.nav.cta}</span>
          </a>
        </div>

        {/* Mobile controls */}
        <div className="flex lg:hidden items-center gap-2">
          <button
            type="button"
            onClick={onToggleLang}
            className="pill-chrome px-2.5 py-2 rounded-full text-xs font-mono font-medium text-[var(--text-secondary)]"
            aria-label="Cambiar idioma"
          >
            {lang.toUpperCase()}
          </button>
          <a
            href="#descarga"
            className="inline-flex items-center gap-1.5 px-3.5 py-2 rounded-full text-xs font-semibold bg-[var(--accent)] text-[var(--accent-ink)]"
          >
            <ArrowDownToLine className="w-3.5 h-3.5" strokeWidth={2} />
            <span>{t.nav.cta}</span>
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
        <div className="lg:hidden mt-2.5 max-w-[1220px] mx-auto pill-chrome rounded-2xl p-4 space-y-3">
          <nav className="flex flex-col gap-0.5">
            {navItems.map((item) => (
              <a
                key={item.href}
                href={item.href}
                onClick={() => setMobileOpen(false)}
                className="px-3 py-2.5 rounded-xl text-sm font-medium text-[var(--text-primary)] hover:bg-[var(--accent-surface)]"
              >
                {item.label}
              </a>
            ))}
          </nav>
          <div className="pt-2.5 hairline-t flex flex-wrap gap-1.5">
            {themeOptions.map((opt) => {
              const Icon = opt.icon;
              const active = theme === opt.id;
              return (
                <button
                  key={opt.id}
                  type="button"
                  onClick={() => onChangeTheme(opt.id)}
                  className={`inline-flex items-center gap-1.5 px-3 py-1.5 rounded-full text-xs font-medium ${
                    active
                      ? 'bg-[var(--accent)] text-[var(--accent-ink)]'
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
