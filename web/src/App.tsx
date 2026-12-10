import { useEffect, useRef, useState } from 'react';
import gsap from 'gsap';
import { ScrollTrigger } from 'gsap/ScrollTrigger';
import { useGSAP } from '@gsap/react';
import {
  BarLayout,
  HctSeed,
  Lang,
  SECTION_WAYPOINTS,
  ThemePreset,
} from './data/content';
import { useGithubRelease } from './hooks/useGithubRelease';
import { LoomBarNav } from './components/LoomBarNav';
import { ForestHero } from './components/ForestHero';
import { WebSpotlight } from './components/WebSpotlight';
import { PresetComparator } from './components/PresetComparator';
import { SubsystemLedger } from './components/SubsystemLedger';
import { GallerySection } from './components/GallerySection';
import { SpecLedger } from './components/SpecLedger';
import { FaqSection } from './components/FaqSection';
import { DownloadCenter } from './components/DownloadCenter';
import { DeveloperSection } from './components/DeveloperSection';
import { Footer } from './components/Footer';

gsap.registerPlugin(ScrollTrigger, useGSAP);

export function App() {
  const [lang, setLang] = useState<Lang>('es');
  const [theme, setTheme] = useState<ThemePreset>('forest-gold');
  const [seed, setSeed] = useState<HctSeed>('forest-gold');
  const [barLayout, setBarLayout] = useState<BarLayout>('pills');
  const [activeSection, setActiveSection] = useState<string>('inicio');
  const [spotlightOpen, setSpotlightOpen] = useState<boolean>(false);
  const containerRef = useRef<HTMLDivElement>(null);

  const {
    release,
    recentReleases,
    setupAsset,
    portableAsset,
    checksumAsset,
    isLive,
  } = useGithubRelease();

  useEffect(() => {
    document.documentElement.setAttribute('data-theme', theme);
    document.documentElement.setAttribute('data-seed', seed);
    document.documentElement.lang = lang;
  }, [theme, seed, lang]);

  // Global Ctrl+K / Cmd+K to open Web Spotlight
  useEffect(() => {
    function onKeyDown(e: KeyboardEvent) {
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
        e.preventDefault();
        setSpotlightOpen((prev) => !prev);
      }
    }
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, []);

  // Track active section in LoomBarNav workspace pills
  useEffect(() => {
    const ids = SECTION_WAYPOINTS.map((w) => w.id);
    const elements = ids
      .map((id) => document.getElementById(id))
      .filter((el): el is HTMLElement => Boolean(el));
    if (elements.length === 0) return;

    const observer = new IntersectionObserver(
      (entries) => {
        const visible = entries
          .filter((entry) => entry.isIntersecting)
          .sort((a, b) => b.intersectionRatio - a.intersectionRatio);
        if (visible[0]?.target.id) {
          setActiveSection(visible[0].target.id);
        }
      },
      { rootMargin: '-25% 0px -55% 0px', threshold: [0.1, 0.35, 0.6] }
    );

    elements.forEach((el) => observer.observe(el));
    return () => observer.disconnect();
  }, []);

  function handleChangeTheme(nextTheme: ThemePreset) {
    setTheme(nextTheme);
    if (nextTheme === 'glass-dark' && (seed === 'forest-gold' || seed === 'forest-mist')) {
      setSeed('loom-indigo');
    } else if (nextTheme === 'forest-gold' && seed === 'loom-indigo') {
      setSeed('forest-gold');
    }
  }

  useGSAP(
    () => {
      const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
      if (reduced) return;

      gsap.from('.hero-rise', {
        opacity: 0,
        y: 18,
        duration: 0.68,
        stagger: 0.08,
        ease: 'power3.out',
        clearProps: 'transform,opacity',
      });

      gsap.utils.toArray<HTMLElement>('.glass-reveal').forEach((el) => {
        gsap.from(el, {
          opacity: 0,
          y: 22,
          scale: 0.988,
          duration: 0.72,
          ease: 'power3.out',
          clearProps: 'transform,opacity',
          scrollTrigger: {
            trigger: el,
            start: 'top 88%',
            once: true,
          },
        });
      });
    },
    { scope: containerRef }
  );

  return (
    <div ref={containerRef} className="min-h-screen relative">
      {/* Simulated LoomDesktop ii_bar (Píldoras / Flotante / Continua + TopHub + Spotlight) */}
      <LoomBarNav
        lang={lang}
        onToggleLang={() => setLang((prev) => (prev === 'es' ? 'en' : 'es'))}
        theme={theme}
        onChangeTheme={handleChangeTheme}
        seed={seed}
        onChangeSeed={setSeed}
        barLayout={barLayout}
        onChangeBarLayout={setBarLayout}
        activeSection={activeSection}
        onOpenSpotlight={() => setSpotlightOpen(true)}
        version={release.tag_name}
        downloadUrl={setupAsset.browser_download_url}
      />

      <main>
        {/* 1. Hero atmosférico de bosque + video real y Dock interactivo */}
        <ForestHero
          lang={lang}
          seed={seed}
          onChangeSeed={setSeed}
          onOpenSpotlight={() => setSpotlightOpen(true)}
          release={release}
          setupAsset={setupAsset}
        />

        {/* 2. Comparador interactivo: Bosque Niebla ↔ Valle Dorado y Material 3 ↔ Liquid Glass */}
        <PresetComparator lang={lang} />

        {/* 3. Beneficios cotidianos y personalización */}
        <SubsystemLedger lang={lang} />

        {/* 4. Galería real en Windows 11 */}
        <GallerySection lang={lang} />

        {/* 5. Rendimiento ligero */}
        <SpecLedger lang={lang} />

        {/* 6. Preguntas frecuentes */}
        <FaqSection lang={lang} />

        {/* 7. Descarga gratis desde GitHub */}
        <DownloadCenter
          lang={lang}
          release={release}
          setupAsset={setupAsset}
          portableAsset={portableAsset}
          isLive={isLive}
        />

        {/* 8. Sección para desarrolladores y usuarios avanzados */}
        <DeveloperSection
          lang={lang}
          recentReleases={recentReleases}
          setupAsset={setupAsset}
          checksumAsset={checksumAsset}
        />
      </main>

      <Footer lang={lang} />

      {/* Working Web Spotlight (Ctrl+K) */}
      <WebSpotlight
        open={spotlightOpen}
        onClose={() => setSpotlightOpen(false)}
        lang={lang}
        onSelectSeed={setSeed}
        onSelectTheme={handleChangeTheme}
        onSelectBarLayout={setBarLayout}
        downloadUrl={setupAsset.browser_download_url}
      />
    </div>
  );
}

export default App;
