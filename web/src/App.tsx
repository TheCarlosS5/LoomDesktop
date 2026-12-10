import { useEffect, useRef, useState } from 'react';
import gsap from 'gsap';
import { ScrollTrigger } from 'gsap/ScrollTrigger';
import { useGSAP } from '@gsap/react';
import { HctSeed, Lang, ThemePreset } from './data/content';
import { useGithubRelease } from './hooks/useGithubRelease';
import { Navbar } from './components/Navbar';
import { InterlockingHero } from './components/InterlockingHero';
import { SpecLedger } from './components/SpecLedger';
import { PresetComparator } from './components/PresetComparator';
import { SubsystemLedger } from './components/SubsystemLedger';
import { GallerySection } from './components/GallerySection';
import { ShortcutsSection } from './components/ShortcutsSection';
import { DownloadCenter } from './components/DownloadCenter';
import { Footer } from './components/Footer';

gsap.registerPlugin(ScrollTrigger, useGSAP);

export function App() {
  const [lang, setLang] = useState<Lang>('es');
  const [theme, setTheme] = useState<ThemePreset>('m3e-dark');
  const [seed, setSeed] = useState<HctSeed>('indigo');
  const containerRef = useRef<HTMLDivElement>(null);

  const {
    release,
    recentReleases,
    setupAsset,
    portableAsset,
    checksumAsset,
    loading,
    isLive,
  } = useGithubRelease();

  useEffect(() => {
    document.documentElement.setAttribute('data-theme', theme);
    document.documentElement.setAttribute('data-seed', seed);
    document.documentElement.lang = lang;
  }, [theme, seed, lang]);

  useGSAP(
    () => {
      const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
      if (reduced) return;

      gsap.from('.hero-tile', {
        opacity: 0,
        y: 14,
        duration: 0.55,
        stagger: 0.07,
        ease: 'power3.out',
        clearProps: 'transform,opacity',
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
        onChangeTheme={setTheme}
        version={release.tag_name}
      />

      <main>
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

        <SpecLedger lang={lang} />
        <PresetComparator lang={lang} />
        <SubsystemLedger lang={lang} />
        <GallerySection lang={lang} />
        <ShortcutsSection lang={lang} />

        <DownloadCenter
          lang={lang}
          release={release}
          recentReleases={recentReleases}
          setupAsset={setupAsset}
          portableAsset={portableAsset}
          checksumAsset={checksumAsset}
          loading={loading}
          isLive={isLive}
        />
      </main>

      <Footer lang={lang} />
    </div>
  );
}

export default App;
