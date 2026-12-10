import { useEffect, useRef, useState } from 'react';
import gsap from 'gsap';
import { ScrollTrigger } from 'gsap/ScrollTrigger';
import { useGSAP } from '@gsap/react';
import { HctSeed, Lang, ThemePreset } from './data/content';
import { useGithubRelease } from './hooks/useGithubRelease';
import { Navbar } from './components/Navbar';
import { InterlockingHero } from './components/InterlockingHero';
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

  function handleChangeTheme(nextTheme: ThemePreset) {
    setTheme(nextTheme);
    if (nextTheme === 'glass-dark' && seed === 'forest-gold') {
      setSeed('loom-indigo');
    } else if (nextTheme === 'forest-gold' && seed === 'loom-indigo') {
      setSeed('forest-gold');
    }
  }

  useGSAP(
    () => {
      const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
      if (reduced) return;

      gsap.from('.hero-tile', {
        opacity: 0,
        y: 16,
        scale: 0.985,
        duration: 0.65,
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
            start: 'top 86%',
            once: true,
          },
        });
      });
    },
    { scope: containerRef }
  );

  return (
    <div ref={containerRef} className="min-h-screen relative">
      <Navbar
        lang={lang}
        onToggleLang={() => setLang((prev) => (prev === 'es' ? 'en' : 'es'))}
        theme={theme}
        onChangeTheme={handleChangeTheme}
        version={release.tag_name}
      />

      <main>
        {/* 1. Presentación principal + sandbox interactivo */}
        <InterlockingHero
          lang={lang}
          theme={theme}
          seed={seed}
          onChangeSeed={setSeed}
          release={release}
          setupAsset={setupAsset}
          portableAsset={portableAsset}
          isLive={isLive}
        />

        {/* 2. Comparador interactivo de estilos */}
        <PresetComparator lang={lang} />

        {/* 3. Beneficios cotidianos y personalización */}
        <SubsystemLedger lang={lang} />

        {/* 4. Galería real de escritorios */}
        <GallerySection lang={lang} />

        {/* 5. Rendimiento ligero con contexto honesto */}
        <SpecLedger lang={lang} />

        {/* 6. Preguntas frecuentes y tranquilidad */}
        <FaqSection lang={lang} />

        {/* 7. Descarga sencilla para Windows 11 */}
        <DownloadCenter
          lang={lang}
          release={release}
          setupAsset={setupAsset}
          portableAsset={portableAsset}
          isLive={isLive}
        />

        {/* 8. Información técnica, SHA-256, atajos y releases para devs */}
        <DeveloperSection
          lang={lang}
          recentReleases={recentReleases}
          setupAsset={setupAsset}
          checksumAsset={checksumAsset}
        />
      </main>

      <Footer lang={lang} />
    </div>
  );
}

export default App;
