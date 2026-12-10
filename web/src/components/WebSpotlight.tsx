import { useEffect, useMemo, useRef, useState } from 'react';
import {
  ArrowDownToLine,
  Calculator,
  Compass,
  Palette,
  Search,
  Sparkles,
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

interface WebSpotlightProps {
  open: boolean;
  onClose: () => void;
  lang: Lang;
  onSelectSeed: (seed: HctSeed) => void;
  onSelectTheme: (theme: ThemePreset) => void;
  onSelectBarLayout: (layout: BarLayout) => void;
  downloadUrl: string;
}

interface SpotlightEntry {
  id: string;
  kind: 'calc' | 'section' | 'action';
  title: string;
  subtitle: string;
  run: () => void;
}

function safeEvalMath(input: string): string | null {
  const cleaned = input.replace(/^=\s*/, '').replace(/,/g, '.').trim();
  if (!cleaned || !/^[0-9+\-*/().%\s^]+$/.test(cleaned)) return null;
  if (!/[+\-*/^%]/.test(cleaned)) return null;
  try {
    const normalized = cleaned.replace(/\^/g, '**').replace(/(\d+(?:\.\d+)?)%/g, '($1/100)');
    // Safe restricted arithmetic evaluation (only digits & math operators verified above)
    const result = Function(`"use strict"; return (${normalized});`)();
    if (typeof result === 'number' && Number.isFinite(result)) {
      return Number.isInteger(result) ? String(result) : Number(result.toFixed(4)).toString();
    }
    return null;
  } catch {
    return null;
  }
}

export function WebSpotlight({
  open,
  onClose,
  lang,
  onSelectSeed,
  onSelectTheme,
  onSelectBarLayout,
  downloadUrl,
}: WebSpotlightProps) {
  const [query, setQuery] = useState('');
  const [selectedIndex, setSelectedIndex] = useState(0);
  const inputRef = useRef<HTMLInputElement>(null);
  const t = COPY[lang].bar;

  useEffect(() => {
    if (!open) return;
    setQuery('');
    setSelectedIndex(0);
    const id = window.setTimeout(() => inputRef.current?.focus(), 20);
    return () => window.clearTimeout(id);
  }, [open]);

  const entries = useMemo<SpotlightEntry[]>(() => {
    const list: SpotlightEntry[] = [];
    const q = query.trim().toLowerCase();

    const mathResult = safeEvalMath(query);
    if (mathResult !== null) {
      list.push({
        id: 'calc',
        kind: 'calc',
        title: `= ${mathResult}`,
        subtitle:
          lang === 'es'
            ? 'Calculadora instantánea (Enter para copiar resultado)'
            : 'Instant calculator (Enter to copy result)',
        run: () => {
          navigator.clipboard?.writeText(mathResult).catch(() => {});
          onClose();
        },
      });
    }

    const actions: SpotlightEntry[] = [
      {
        id: 'act-download',
        kind: 'action',
        title: lang === 'es' ? '/descargar — Descargar LoomDesktop (.exe)' : '/download — Download LoomDesktop (.exe)',
        subtitle: 'GitHub Releases · Windows 11 x64',
        run: () => {
          window.location.href = downloadUrl;
          onClose();
        },
      },
      ...HCT_SEEDS.map((s) => ({
        id: `seed-${s.id}`,
        kind: 'action' as const,
        title: `/${(lang === 'es' ? s.labelEs : s.labelEn).toLowerCase().replace(/\s+/g, '')} — ${
          lang === 'es' ? `Paleta ${s.labelEs}` : `${s.labelEn} palette`
        }`,
        subtitle: lang === 'es' ? 'Cambiar colores de la web al instante' : 'Switch website palette live',
        run: () => {
          onSelectTheme(s.id === 'loom-indigo' ? 'glass-dark' : 'forest-gold');
          onSelectSeed(s.id);
          onClose();
        },
      })),
      {
        id: 'act-light',
        kind: 'action',
        title: lang === 'es' ? '/marfil — Cambiar a modo claro botánico' : '/ivory — Switch to light botanical mode',
        subtitle: lang === 'es' ? 'Tema claro Marfil' : 'Ivory light theme',
        run: () => {
          onSelectTheme('m3e-light');
          onClose();
        },
      },
      {
        id: 'act-pills',
        kind: 'action',
        title: lang === 'es' ? '/pildoras — Barra superior en islas separadas' : '/islands — Detached pill top bar',
        subtitle: 'ii_bar · Píldoras',
        run: () => {
          onSelectBarLayout('pills');
          onClose();
        },
      },
      {
        id: 'act-floating',
        kind: 'action',
        title: lang === 'es' ? '/flotante — Barra superior flotante continua' : '/floating — Floating top bar',
        subtitle: 'ii_bar · Flotante',
        run: () => {
          onSelectBarLayout('floating');
          onClose();
        },
      },
      {
        id: 'act-continuous',
        kind: 'action',
        title: lang === 'es' ? '/continua — Barra superior de borde a borde' : '/fullbar — Edge-to-edge top bar',
        subtitle: 'ii_bar · Continua',
        run: () => {
          onSelectBarLayout('continuous');
          onClose();
        },
      },
    ];

    const sections: SpotlightEntry[] = [
      ...SECTION_WAYPOINTS.map((wp) => ({
        id: `sec-${wp.id}`,
        kind: 'section' as const,
        title: lang === 'es' ? wp.labelEs : wp.labelEn,
        subtitle: lang === 'es' ? `Ir a la sección #${wp.id}` : `Jump to #${wp.id}`,
        run: () => {
          const el = document.getElementById(wp.id);
          el?.scrollIntoView({ behavior: 'smooth' });
          onClose();
        },
      })),
      {
        id: 'sec-dev',
        kind: 'section',
        title: lang === 'es' ? 'Para desarrolladores y SHA-256' : 'Developers & SHA-256',
        subtitle: 'C++20 · DirectComposition · Atajos',
        run: () => {
          document.getElementById('desarrolladores')?.scrollIntoView({ behavior: 'smooth' });
          onClose();
        },
      },
    ];

    const combined = [...sections, ...actions];
    const filtered = q
      ? combined.filter(
          (item) =>
            item.title.toLowerCase().includes(q) ||
            item.subtitle.toLowerCase().includes(q)
        )
      : combined.slice(0, 7);

    return [...list, ...filtered].slice(0, 8);
  }, [query, lang, downloadUrl, onClose, onSelectSeed, onSelectTheme, onSelectBarLayout]);

  useEffect(() => {
    setSelectedIndex(0);
  }, [query]);

  if (!open) return null;

  function handleKeyDown(e: React.KeyboardEvent) {
    if (e.key === 'Escape') {
      e.preventDefault();
      onClose();
    } else if (e.key === 'ArrowDown') {
      e.preventDefault();
      setSelectedIndex((i) => (entries.length ? (i + 1) % entries.length : 0));
    } else if (e.key === 'ArrowUp') {
      e.preventDefault();
      setSelectedIndex((i) =>
        entries.length ? (i - 1 + entries.length) % entries.length : 0
      );
    } else if (e.key === 'Enter' && entries[selectedIndex]) {
      e.preventDefault();
      entries[selectedIndex].run();
    }
  }

  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-label="Loom Spotlight"
      className="fixed inset-0 z-50 bg-black/55 backdrop-blur-md flex items-start justify-center pt-[12vh] px-4"
      onClick={onClose}
    >
      <div
        className="glass-panel-strong w-full max-w-2xl rounded-3xl overflow-hidden shadow-2xl"
        onClick={(e) => e.stopPropagation()}
        onKeyDown={handleKeyDown}
      >
        {/* Search Input Row */}
        <div className="flex items-center gap-3 px-5 py-4 hairline-b">
          <Search className="w-5 h-5 text-[var(--accent)] shrink-0" strokeWidth={2} />
          <input
            ref={inputRef}
            type="text"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder={t.searchPlaceholder}
            className="w-full bg-transparent text-base text-[var(--text-primary)] placeholder:text-[var(--text-muted)] focus:outline-none"
          />
          <button
            type="button"
            onClick={onClose}
            aria-label="Cerrar Spotlight"
            className="p-1.5 rounded-full text-[var(--text-muted)] hover:text-[var(--text-primary)] hover:bg-[var(--accent-surface)] cursor-pointer"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        {/* Results */}
        <div className="p-2.5 max-h-[52vh] overflow-y-auto space-y-1">
          {entries.length === 0 ? (
            <div className="px-4 py-8 text-center text-sm text-[var(--text-muted)]">
              {lang === 'es'
                ? 'Prueba escribiendo «25*48», «/bosque», «/indigo» o «descarga».'
                : 'Try typing "25*48", "/forest", "/indigo", or "download".'}
            </div>
          ) : (
            entries.map((entry, idx) => {
              const active = idx === selectedIndex;
              const Icon =
                entry.kind === 'calc'
                  ? Calculator
                  : entry.id === 'act-download'
                  ? ArrowDownToLine
                  : entry.kind === 'action'
                  ? Palette
                  : Compass;
              return (
                <button
                  key={entry.id}
                  type="button"
                  onMouseEnter={() => setSelectedIndex(idx)}
                  onClick={entry.run}
                  className={`w-full px-3.5 py-2.5 rounded-2xl flex items-center justify-between gap-3 text-left transition-colors cursor-pointer ${
                    active
                      ? 'bg-[var(--accent)] text-[var(--accent-ink)]'
                      : 'text-[var(--text-primary)] hover:bg-[var(--accent-surface)]'
                  }`}
                >
                  <div className="flex items-center gap-3 min-w-0">
                    <span
                      className={`w-8 h-8 rounded-xl flex items-center justify-center shrink-0 ${
                        active ? 'bg-black/15' : 'bg-[var(--accent-surface)] text-[var(--accent)]'
                      }`}
                    >
                      <Icon className="w-4 h-4" strokeWidth={1.9} />
                    </span>
                    <div className="min-w-0">
                      <div className="text-sm font-semibold truncate">{entry.title}</div>
                      <div
                        className={`text-xs truncate ${
                          active ? 'opacity-80' : 'text-[var(--text-muted)]'
                        }`}
                      >
                        {entry.subtitle}
                      </div>
                    </div>
                  </div>
                  <Sparkles className={`w-3.5 h-3.5 shrink-0 ${active ? 'opacity-80' : 'opacity-0'}`} />
                </button>
              );
            })
          )}
        </div>

        {/* Bottom hint */}
        <div className="px-5 py-2.5 hairline-t flex items-center justify-between text-xs text-[var(--text-muted)] font-mono">
          <span>↑↓ · Enter · Esc</span>
          <span>Loom Spotlight · Live Demo</span>
        </div>
      </div>
    </div>
  );
}
