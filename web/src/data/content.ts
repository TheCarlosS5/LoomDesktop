export type Lang = 'es' | 'en';
export type ThemePreset = 'forest-gold' | 'glass-dark' | 'm3e-light';
export type HctSeed = 'forest-gold' | 'forest-mist' | 'loom-indigo' | 'amethyst' | 'sapphire';
export type BarLayout = 'pills' | 'floating' | 'continuous';

export interface SeedOption {
  id: HctSeed;
  swatch: string;
  ringBg: string;
  labelEs: string;
  labelEn: string;
  wallpaper: string;
}

export const HCT_SEEDS: SeedOption[] = [
  {
    id: 'forest-gold',
    swatch: '#E6C173',
    ringBg: '#122C21',
    labelEs: 'Bosque & Oro',
    labelEn: 'Forest & Gold',
    wallpaper: './media/forest/forest-mist.jpg',
  },
  {
    id: 'forest-mist',
    swatch: '#8DE0B2',
    ringBg: '#143025',
    labelEs: 'Bosque Niebla',
    labelEn: 'Misty Forest',
    wallpaper: './media/forest/forest-mist.jpg',
  },
  {
    id: 'loom-indigo',
    swatch: '#B4C5FF',
    ringBg: '#111930',
    labelEs: 'Índigo Logo',
    labelEn: 'Logo Indigo',
    wallpaper: './media/forest/forest-trail.jpg',
  },
  {
    id: 'amethyst',
    swatch: '#D4BDFF',
    ringBg: '#1F1636',
    labelEs: 'Amatista',
    labelEn: 'Amethyst',
    wallpaper: './media/forest/forest-mist.jpg',
  },
  {
    id: 'sapphire',
    swatch: '#8AD0FF',
    ringBg: '#102236',
    labelEs: 'Zafiro',
    labelEn: 'Sapphire',
    wallpaper: './media/forest/forest-trail.jpg',
  },
];

export interface SectionWaypoint {
  id: string;
  labelEs: string;
  labelEn: string;
}

export const SECTION_WAYPOINTS: SectionWaypoint[] = [
  { id: 'inicio', labelEs: 'Inicio', labelEn: 'Home' },
  { id: 'presets', labelEs: 'Estilos', labelEn: 'Styles' },
  { id: 'experiencia', labelEs: 'Funciones', labelEn: 'Features' },
  { id: 'galeria', labelEs: 'Galería', labelEn: 'Gallery' },
  { id: 'faq', labelEs: 'Preguntas', labelEn: 'FAQ' },
  { id: 'descarga', labelEs: 'Descarga', labelEn: 'Download' },
];

export interface ShortcutItem {
  keys: string[];
  es: string;
  en: string;
  group: 'focus' | 'panels' | 'system';
}

export interface GalleryItem {
  id: string;
  src: string;
  shortEs: string;
  shortEn: string;
  titleEs: string;
  titleEn: string;
  captionEs: string;
  captionEn: string;
  tag: 'Bosque' | 'Material 3' | 'Liquid Glass';
}

export interface ExperienceFeature {
  id: string;
  titleEs: string;
  titleEn: string;
  summaryEs: string;
  summaryEn: string;
  highlightsEs: string[];
  highlightsEn: string[];
  image: string;
  plateNoteEs: string;
  plateNoteEn: string;
}

export interface FaqItem {
  id: string;
  qEs: string;
  aEs: string;
  qEn: string;
  aEn: string;
}

export const COPY = {
  es: {
    bar: {
      searchPlaceholder: 'Buscar sección, escribir cálculo (ej. 24*60) o /bosque, /oro, /indigo…',
      searchHint: 'Ctrl+K',
      hubTitle: 'Panel rápido de la web',
      hubPalette: 'Paleta en vivo',
      hubBarStyle: 'Estilo de esta barra (ii_bar)',
      hubBarStyles: [
        { id: 'pills', label: 'Píldoras' },
        { id: 'floating', label: 'Flotante' },
        { id: 'continuous', label: 'Continua' },
      ],
      hubMode: 'Ambiente',
      cta: 'Descargar',
    },
    themes: {
      'forest-gold': 'Bosque',
      'glass-dark': 'Glass',
      'm3e-light': 'Marfil',
    },
    hero: {
      titleLead: 'Tu escritorio.',
      titleAccent: 'Tus reglas.',
      description:
        'Dale a Windows 11 una estética viva: pon tu fondo de bosque favorito y mira cómo la barra, el Dock, los widgets y los paneles adoptan sus colores al instante, sin ralentizar tu PC.',
      btnPrimary: 'Descargar gratis',
      btnSecondary: 'Buscador · Ctrl+K',
      liveBadge: 'Grabación y capturas reales en Windows 11',
      scenes: [
        {
          id: 'video',
          label: 'Video',
          sub: 'TopHub, Spotlight y Panel en vivo',
          type: 'video' as const,
          src: './media/forest/loom-forest-demo.mp4',
          poster: './media/forest/loom-forest-desktop.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'desktop',
          label: 'Bosque',
          sub: 'Colores extraídos del fondo en vivo',
          type: 'image' as const,
          src: './media/forest/loom-forest-desktop.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'gold',
          label: 'Dorado',
          sub: 'Paleta dorada automática sobre bosque',
          type: 'image' as const,
          src: './media/forest/loom-forest-gold.jpg',
          seed: 'forest-gold' as HctSeed,
          bg: './media/forest/forest-gold.jpg',
        },
        {
          id: 'hub',
          label: 'TopHub',
          sub: 'Reloj, calendario, música y GIF',
          type: 'image' as const,
          src: './media/forest/loom-forest-hub.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'panel',
          label: 'Panel',
          sub: 'Ajustes, brillo y notificaciones',
          type: 'image' as const,
          src: './media/forest/loom-forest-panel.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-trail.jpg',
        },
      ],
      quickSpecs: ['Gratis · Código abierto', 'Sin permisos de admin', '30–55 MB de RAM'],
    },
    compareSection: {
      heading: 'Un fondo nuevo. Un escritorio distinto.',
      sub: 'Cambia de fondo o alterna entre Material 3 y macOS Liquid Glass en un clic. Arrastra la cortina sobre capturas reales del mismo Windows 11.',
      modes: [
        {
          id: 'forest-vs-gold',
          label: 'Bosque Niebla ↔ Valle Dorado',
          leftLabel: 'Bosque con niebla (Verde automático)',
          rightLabel: 'Valle dorado (Oro automático)',
          leftSrc: './media/forest/loom-forest-desktop.jpg',
          rightSrc: './media/forest/loom-forest-gold.jpg',
        },
        {
          id: 'm3e-vs-glass',
          label: 'Material 3 ↔ macOS Liquid Glass',
          leftLabel: 'Material 3 Expressive',
          rightLabel: 'macOS / iOS Liquid Glass',
          leftSrc: './media/forest/loom-forest-hub.jpg',
          rightSrc: './media/macos-control-center.png',
        },
      ],
      dragHint: 'Arrastra la cortina o usa ← →',
    },
    experienceSection: {
      heading: 'Descubre todo lo que puedes hacer.',
      sub: 'Cada detalle está pensado para que tu escritorio se sienta personal, fluido y cómodo desde el primer minuto.',
    },
    gallerySection: {
      heading: 'Capturas reales en Windows 11.',
      sub: 'Tomadas directamente en un portátil con Windows 11 usando LoomDesktop sobre fondos de bosque y en modo Liquid Glass.',
      filters: {
        all: 'Todas',
        forest: 'Bosque',
        m3e: 'Material 3',
        glass: 'Liquid Glass',
      },
      expand: 'Ver en grande',
    },
    performanceSection: {
      heading: 'Bonito por fuera. Ligero por dentro.',
      sub: 'LoomDesktop corre de forma nativa sin navegadores ocultos ni capas pesadas: tu PC responde igual de rápido al estudiar, diseñar o jugar.',
      disclaimer:
        'Medido en el Administrador de tareas de Windows 11 x64 en reposo con barra, dock y widgets activos; el consumo aumenta solo mientras hay animaciones activas.',
      metrics: [
        { label: 'En reposo', value: '0.0% CPU', note: 'Consumo mínimo sin animaciones' },
        { label: 'Memoria RAM', value: '30–55 MB', note: 'Menos que una pestaña web' },
        { label: 'Al encender', value: '< 400 ms', note: 'Listo casi al instante' },
        { label: 'Tipografía', value: '21 fuentes', note: 'Incluidas y listas en vivo' },
        { label: 'En juegos', value: 'Auto-pausa', note: 'Se aparta en pantalla completa' },
      ],
    },
    faqSection: {
      heading: 'Preguntas frecuentes antes de instalar.',
      sub: 'Respuestas directas sobre seguridad, juegos y cómo regresar a tu Windows de siempre.',
    },
    downloadSection: {
      heading: 'Descarga gratis para Windows 11.',
      sub: 'Instalación rápida en menos de un minuto directamente desde GitHub. Sin cuenta, sin publicidad y 100% código abierto.',
      steps: [
        'Descarga el instalador para Windows 11 (64 bits).',
        'Ejecútalo sin permisos de administrador y elige tu fondo favorito.',
        '¿Quieres volver a tu barra de Windows? Pulsa Ctrl + Alt + Shift + Q.',
      ],
      installerTitle: 'Instalador recomendado para Windows 11',
      installerMeta:
        'Asistente en español e inglés · Sin permisos de administrador · Actualizaciones automáticas',
      installerBtn: 'Descargar gratis (.exe)',
      portableTitle: 'Versión portátil (.zip)',
      portableMeta: 'Sin instalación: descomprime donde quieras y abre loom-host.exe',
      portableBtn: 'Descargar portátil (.zip)',
      warningTitle: '¿Usas StartAllBack?',
      warningBody:
        'Deshabilítalo antes de probar LoomDesktop para evitar conflictos con la barra de tareas y el menú Inicio.',
      recoveryTitle: 'Siempre reversible:',
      recoveryBody:
        'al cerrar Loom con Ctrl + Alt + Shift + Q o desinstalarlo, tu barra original de Windows vuelve intacta.',
      published: 'Actualizado',
      downloadsCount: 'descargas',
    },
    devSection: {
      heading: 'Para desarrolladores y usuarios avanzados.',
      sub: 'Escrito desde cero en C++20, Direct2D 1.3, DirectWrite y DirectComposition bajo licencia MIT. Sin Electron, sin QML, sin WebView y sin inyección de DLLs.',
      techSpecs: [
        { label: 'Motor gráfico', value: 'C++20 · Direct2D 1.3 · DirectComposition (CRT estático)' },
        { label: 'Sistema y avisos', value: 'Win32 / WinRT · wpndatabase.db solo lectura sin MSIX' },
        { label: 'Color y layout', value: 'Material Color Utilities (HCT) + Meta Yoga' },
        { label: 'Actualizador', value: 'Verificación obligatoria SHA-256 + rescate en loom-host' },
      ],
      shortcutsTitle: 'Atajos de teclado completos',
      shortcutsGroups: {
        focus: 'Navegación y ventanas',
        panels: 'Paneles y fondos',
        system: 'Sistema y salida segura',
      },
      checksumLabel: 'Verificación de archivos (SHA-256)',
      checksumLink: 'Abrir SHA256SUMS.txt',
      copied: 'Copiado',
      copy: 'Copiar',
      changelogHeading: 'Historial de versiones en GitHub',
      allReleases: 'Ver todas las releases',
      sourceRepo: 'Explorar código en GitHub',
      docsArch: 'Arquitectura',
    },
    footer: {
      tagline: 'Personalización nativa para Windows 11 · Código abierto (MIT)',
      guide: 'Guía de uso',
      changelog: 'Novedades',
      architecture: 'Arquitectura',
      releases: 'GitHub',
    },
  },
  en: {
    bar: {
      searchPlaceholder: 'Jump to section, compute math (e.g. 24*60), or /forest, /indigo…',
      searchHint: 'Ctrl+K',
      hubTitle: 'Live Web Hub',
      hubPalette: 'Live palette',
      hubBarStyle: 'Style of this bar (ii_bar)',
      hubBarStyles: [
        { id: 'pills', label: 'Islands' },
        { id: 'floating', label: 'Floating' },
        { id: 'continuous', label: 'Full bar' },
      ],
      hubMode: 'Atmosphere',
      cta: 'Download',
    },
    themes: {
      'forest-gold': 'Forest',
      'glass-dark': 'Glass',
      'm3e-light': 'Ivory',
    },
    hero: {
      titleLead: 'Your desktop.',
      titleAccent: 'Your rules.',
      description:
        'Give Windows 11 a living aesthetic: set your favorite forest wallpaper and watch the bar, Dock, widgets, and panels adopt its palette immediately—without slowing down your PC.',
      btnPrimary: 'Download free',
      btnSecondary: 'Spotlight · Ctrl+K',
      liveBadge: 'Real video & captures on Windows 11',
      scenes: [
        {
          id: 'video',
          label: 'Video',
          sub: 'TopHub, Spotlight & Panel in motion',
          type: 'video' as const,
          src: './media/forest/loom-forest-demo.mp4',
          poster: './media/forest/loom-forest-desktop.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'desktop',
          label: 'Misty',
          sub: 'Colors extracted live from wallpaper',
          type: 'image' as const,
          src: './media/forest/loom-forest-desktop.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'gold',
          label: 'Gold',
          sub: 'Automatic gold palette on forest pines',
          type: 'image' as const,
          src: './media/forest/loom-forest-gold.jpg',
          seed: 'forest-gold' as HctSeed,
          bg: './media/forest/forest-gold.jpg',
        },
        {
          id: 'hub',
          label: 'TopHub',
          sub: 'Clock, calendar, music & custom GIF',
          type: 'image' as const,
          src: './media/forest/loom-forest-hub.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-mist.jpg',
        },
        {
          id: 'panel',
          label: 'Panel',
          sub: 'Quick controls, brightness & alerts',
          type: 'image' as const,
          src: './media/forest/loom-forest-panel.jpg',
          seed: 'forest-mist' as HctSeed,
          bg: './media/forest/forest-trail.jpg',
        },
      ],
      quickSpecs: ['Free · Open Source', 'No admin rights', '30–55 MB RAM'],
    },
    compareSection: {
      heading: 'New wallpaper. Whole new desktop.',
      sub: 'Switch wallpapers or flip between Material 3 and macOS Liquid Glass in one click. Drag the curtain across real captures of the exact same Windows 11 desktop.',
      modes: [
        {
          id: 'forest-vs-gold',
          label: 'Misty Forest ↔ Golden Valley',
          leftLabel: 'Misty Forest (Auto Sage Green)',
          rightLabel: 'Golden Valley (Auto Gold)',
          leftSrc: './media/forest/loom-forest-desktop.jpg',
          rightSrc: './media/forest/loom-forest-gold.jpg',
        },
        {
          id: 'm3e-vs-glass',
          label: 'Material 3 ↔ macOS Liquid Glass',
          leftLabel: 'Material 3 Expressive',
          rightLabel: 'macOS / iOS Liquid Glass',
          leftSrc: './media/forest/loom-forest-hub.jpg',
          rightSrc: './media/macos-control-center.png',
        },
      ],
      dragHint: 'Drag the curtain or use ← →',
    },
    experienceSection: {
      heading: 'Everything you can customize.',
      sub: 'Crafted to make your daily Windows desktop feel personal, responsive, and effortless from minute one.',
    },
    gallerySection: {
      heading: 'Real captures on Windows 11.',
      sub: 'Captured directly on a Windows 11 laptop running LoomDesktop over forest wallpapers and in Liquid Glass mode.',
      filters: {
        all: 'All',
        forest: 'Forest',
        m3e: 'Material 3',
        glass: 'Liquid Glass',
      },
      expand: 'Full screen',
    },
    performanceSection: {
      heading: 'Expressive outside. Featherweight inside.',
      sub: 'LoomDesktop runs natively without hidden browsers or bloated overlays—your PC stays snappy while working, designing, or gaming.',
      disclaimer:
        'Observed in Windows 11 x64 Task Manager at idle with top bar, dock, and desktop widgets active; usage rises only while animations play.',
      metrics: [
        { label: 'At idle', value: '0.0% CPU', note: 'Minimal background footprint' },
        { label: 'Memory', value: '30–55 MB', note: 'Less than a browser tab' },
        { label: 'Startup', value: '< 400 ms', note: 'Ready almost instantly' },
        { label: 'Fonts', value: '21 styles', note: 'Bundled & switchable live' },
        { label: 'Gaming', value: 'Auto-pause', note: 'Steps aside in fullscreen' },
      ],
    },
    faqSection: {
      heading: 'Common questions before installing.',
      sub: 'Clear answers about safety, gaming, and returning to your standard Windows desktop anytime.',
    },
    downloadSection: {
      heading: 'Download free for Windows 11.',
      sub: 'Set up in under a minute directly from GitHub. No account, no ads, and 100% open source.',
      steps: [
        'Download the Windows 11 (64-bit) installer.',
        'Run it without admin prompts and set your favorite wallpaper.',
        'Want your default Windows taskbar back? Press Ctrl + Alt + Shift + Q.',
      ],
      installerTitle: 'Recommended Windows 11 installer',
      installerMeta:
        'English & Spanish wizard · No admin rights required · Automatic background updates',
      installerBtn: 'Download free (.exe)',
      portableTitle: 'Portable version (.zip)',
      portableMeta: 'No setup needed: unzip anywhere and run loom-host.exe',
      portableBtn: 'Download portable (.zip)',
      warningTitle: 'Using StartAllBack?',
      warningBody:
        'Disable it before launching LoomDesktop to prevent taskbar and Start menu conflicts.',
      recoveryTitle: 'Always reversible:',
      recoveryBody:
        'exiting Loom with Ctrl + Alt + Shift + Q or uninstalling restores your original Windows taskbar immediately.',
      published: 'Updated',
      downloadsCount: 'downloads',
    },
    devSection: {
      heading: 'For developers & power users.',
      sub: 'Built from scratch in C++20, Direct2D 1.3, DirectWrite, and DirectComposition under the MIT License. Zero Electron, zero QML, zero WebView, and zero DLL injection.',
      techSpecs: [
        { label: 'Rendering engine', value: 'C++20 · Direct2D 1.3 · DirectComposition (static CRT)' },
        { label: 'OS integration', value: 'Win32 / WinRT · read-only wpndatabase.db without MSIX' },
        { label: 'Color & layout', value: 'Material Color Utilities (HCT) + Meta Yoga' },
        { label: 'Auto-updater', value: 'Mandatory SHA-256 verification + crash-rescue in loom-host' },
      ],
      shortcutsTitle: 'Full keyboard shortcuts',
      shortcutsGroups: {
        focus: 'Navigation & windows',
        panels: 'Panels & wallpapers',
        system: 'System & safe exit',
      },
      checksumLabel: 'File verification (SHA-256)',
      checksumLink: 'Open SHA256SUMS.txt',
      copied: 'Copied',
      copy: 'Copy',
      changelogHeading: 'GitHub release history',
      allReleases: 'All releases',
      sourceRepo: 'Browse source on GitHub',
      docsArch: 'Architecture',
    },
    footer: {
      tagline: 'Native customization for Windows 11 · Open Source (MIT)',
      guide: 'User Guide',
      changelog: 'Changelog',
      architecture: 'Architecture',
      releases: 'GitHub',
    },
  },
} as const;

export const EXPERIENCE_FEATURES: ExperienceFeature[] = [
  {
    id: 'personalization',
    titleEs: 'Colores vivos que nacen de tu fondo',
    titleEn: 'Living colors extracted from your wallpaper',
    summaryEs:
      'Pon un bosque con niebla, un valle dorado o tu foto favorita: Loom extrae automáticamente una paleta armónica para la barra superior, los widgets, el Dock y los paneles.',
    summaryEn:
      'Set a misty forest, a golden valley, or your favorite photo: Loom automatically extracts a harmonious palette for the top bar, widgets, Dock, and panels.',
    highlightsEs: [
      'Paleta automática desde cualquier fondo o 12 tonos fijos elegibles en vivo',
      '21 fuentes abiertas incluidas para cambiar la personalidad de todo el escritorio',
      'Widgets arrastrables con rejilla magnética: reloj, música, clima, calendario, CPU y Pomodoro',
    ],
    highlightsEn: [
      'Automatic palette from any wallpaper or 12 curated fixed accents live',
      '21 bundled open fonts to transform your entire desktop personality',
      'Magnetic-grid widgets: clock, music, weather, calendar, telemetry, and Pomodoro',
    ],
    image: './media/forest/loom-forest-gold.jpg',
    plateNoteEs: 'Captura real · LoomDesktop adaptándose automáticamente al valle dorado',
    plateNoteEn: 'Real capture · LoomDesktop adapting automatically to Golden Valley',
  },
  {
    id: 'hub-spotlight',
    titleEs: 'Hub superior, buscador rápido y paneles laterales',
    titleEn: 'Top Hub, instant Spotlight & side panels',
    summaryEs:
      'Haz clic en el reloj para abrir tu resumen con calendario, música con letras sincronizadas y tu GIF favorito. Pulsa Alt + Espacio para abrir apps o hacer cálculos al instante.',
    summaryEn:
      'Click the clock for your summary hub with calendar, live synced lyrics, and custom GIF art. Press Alt + Space to launch apps or compute math instantaneously.',
    highlightsEs: [
      'Buscador instantáneo sobre cualquier ventana con apps, calculadora y comandos',
      'Panel derecho con Wi-Fi, Bluetooth, volumen por aplicación y notificaciones descartables',
      'Panel izquierdo con Gemini IA, fondos HD, notas rápidas, portapapeles y temporizador',
    ],
    highlightsEn: [
      'Instant launcher over any window with apps, calculator, and commands',
      'Right panel with Wi-Fi, Bluetooth, per-app volume, and swipeable notifications',
      'Left panel with Gemini AI, HD wallpapers, quick notes, clipboard, and timer',
    ],
    image: './media/forest/loom-forest-hub.jpg',
    plateNoteEs: 'Captura real · Hub superior desplegado sobre el bosque con niebla',
    plateNoteEn: 'Real capture · Top Hub opened over the misty pine forest',
  },
  {
    id: 'animations',
    titleEs: 'Animaciones fluidas y Dock interactivo',
    titleEn: 'Fluid animations & responsive Dock',
    summaryEs:
      'Abrir, cerrar y minimizar ventanas se siente vivo: cada aplicación se recoge hacia su icono exacto en el Dock con rebote físico y vista previa en vivo al pasar el ratón.',
    summaryEn:
      'Opening, closing, and minimizing windows feels natural: every app glides directly into its Dock icon with subtle spring lift and live hover previews.',
    highlightsEs: [
      '4 estilos de animación: Android moderno, Lámpara Mágica estilo macOS, Elástico y Hyprland',
      'Barra superior editable arrastrando módulos y 3 estilos: Continua, Flotante o Píldoras',
      'Reordena iconos en el Dock arrastrándolos directamente con persistencia automática',
    ],
    highlightsEn: [
      '4 animation presets: modern Android morph, macOS Magic Lamp, Elastic, and Hyprland',
      'Drag-editable top bar in 3 layouts: Continuous, Floating, or detached Pill islands',
      'Drag-reorder pinned and open Dock icons with automatic persistence',
    ],
    image: './media/forest/loom-forest-panel.jpg',
    plateNoteEs: 'Captura real · Panel rápido y Dock interactivo en tono bosque',
    plateNoteEn: 'Real capture · Control Center and interactive Dock in forest tone',
  },
  {
    id: 'gaming',
    titleEs: 'Pensado también para jugar sin estorbos',
    titleEn: 'Built for distraction-free gaming',
    summaryEs:
      'Cuando abres un juego o ves una película en pantalla completa, LoomDesktop se aparta automáticamente, pausa sus efectos visuales y cede todos los atajos a tu juego.',
    summaryEn:
      'Whenever a game or movie goes fullscreen, LoomDesktop automatically steps aside, pauses animations, and hands all keyboard shortcuts back to your game.',
    highlightsEs: [
      'Detección automática de pantalla completa exclusiva y ventana sin bordes',
      'Botón rápido de Modo Juego para reducir animaciones y liberar recursos',
      'Menú Inicio accesible si pulsas Win durante una partida y vuelve a ocultarse al cerrar',
    ],
    highlightsEn: [
      'Automatic detection of both exclusive fullscreen and borderless fullscreen games',
      'One-click Game Mode toggle to minimize animations and free system resources',
      'Clean Start Menu overlay if you press Win mid-game, auto-hiding when dismissed',
    ],
    image: './media/power-overlay.png',
    plateNoteEs: 'Captura real · Pantalla de energía centrada al pulsar Alt + F4 en el escritorio',
    plateNoteEn: 'Real capture · Centered Power Overlay via Alt + F4 on the desktop',
  },
];

export const GALLERY_ITEMS: GalleryItem[] = [
  {
    id: 'forest-desktop',
    src: './media/forest/loom-forest-desktop.jpg',
    shortEs: 'Bosque Niebla',
    shortEn: 'Misty Forest',
    titleEs: 'Escritorio real sobre bosque con niebla',
    titleEn: 'Real desktop over misty pine forest',
    captionEs: 'Loom extrajo automáticamente tonos verde salvia para el reloj, widgets, barra superior y Dock.',
    captionEn: 'Loom automatically extracted sage-green tones for the clock, widgets, top bar, and Dock.',
    tag: 'Bosque',
  },
  {
    id: 'forest-gold',
    src: './media/forest/loom-forest-gold.jpg',
    shortEs: 'Valle Dorado',
    shortEn: 'Golden Valley',
    titleEs: 'Bosque y dorado automático en Windows 11',
    titleEn: 'Automatic forest & gold palette on Windows 11',
    captionEs: 'Al cambiar el fondo a un valle dorado, todo el escritorio se tiñe en oro cálido sin configurar nada.',
    captionEn: 'Switching to a golden valley tints the entire desktop in warm gold automatically.',
    tag: 'Bosque',
  },
  {
    id: 'forest-hub',
    src: './media/forest/loom-forest-hub.jpg',
    shortEs: 'Hub Bosque',
    shortEn: 'Forest Hub',
    titleEs: 'Hub superior desplegado en modo Bosque',
    titleEn: 'Top Hub drop-down in Forest mode',
    captionEs: 'Resumen con reloj, calendario, telemetría en vivo, música y tarjeta GIF personalizable.',
    captionEn: 'Summary panel with clock, calendar, live telemetry, music, and custom GIF art.',
    tag: 'Bosque',
  },
  {
    id: 'forest-panel',
    src: './media/forest/loom-forest-panel.jpg',
    shortEs: 'Panel Bosque',
    shortEn: 'Forest Panel',
    titleEs: 'Panel rápido y notificaciones sobre bosque',
    titleEn: 'Quick Controls & notifications over forest',
    captionEs: 'Brillo, volumen, controles rápidos en páginas, notificaciones y calendario en cristal traslúcido.',
    captionEn: 'Brightness, volume, paged quick tiles, notifications, and calendar in translucent glass.',
    tag: 'Bosque',
  },
  {
    id: 'forest-spotlight',
    src: './media/forest/loom-forest-spotlight.jpg',
    shortEs: 'Buscador',
    shortEn: 'Spotlight',
    titleEs: 'Buscador rápido (Alt + Espacio) en modo Bosque',
    titleEn: 'Quick Launcher (Alt + Space) in Forest mode',
    captionEs: 'Abre aplicaciones, haz cálculos o lanza comandos al instante sobre el escritorio.',
    captionEn: 'Launch apps, evaluate math, or trigger commands instantaneously over your desktop.',
    tag: 'Bosque',
  },
  {
    id: 'macos-cc',
    src: './media/macos-control-center.png',
    shortEs: 'Liquid Glass',
    shortEn: 'Liquid Glass',
    titleEs: 'Centro de Control estilo macOS / iOS',
    titleEn: 'macOS / iOS style Control Center',
    captionEs: 'Cambia en 1 clic a vidrio líquido estilo Apple con controles blancos y Dock traslúcido.',
    captionEn: 'Switch in one click to Apple-style liquid glass with crisp white sliders and translucent Dock.',
    tag: 'Liquid Glass',
  },
  {
    id: 'macos-settings',
    src: './media/macos-settings.png',
    shortEs: 'Ajustes Glass',
    shortEn: 'Glass Settings',
    titleEs: 'Ajustes en vivo con semáforos macOS',
    titleEn: 'Live Settings with macOS traffic lights',
    captionEs: 'Personaliza estilos, transparencia, fuentes y animaciones viendo cada ajuste al instante.',
    captionEn: 'Tune styles, transparency, fonts, and animations with instant live preview.',
    tag: 'Liquid Glass',
  },
  {
    id: 'wallpaper-carousel',
    src: './media/wallpaper-carousel.png',
    shortEs: 'Carrusel HD',
    shortEn: 'Wallpapers',
    titleEs: 'Carrusel de fondos de pantalla',
    titleEn: 'Wallpaper Carousel',
    captionEs: 'Explora tu carpeta local o descubre fondos HD online cambiando la paleta al vuelo.',
    captionEn: 'Browse local folders or discover HD wallpapers online while your palette updates live.',
    tag: 'Material 3',
  },
];

export const FAQ_ITEMS: FaqItem[] = [
  {
    id: 'restore',
    qEs: '¿Cómo vuelvo a mi escritorio normal de Windows si quiero dejar de usarlo?',
    aEs: 'En cualquier momento puedes pulsar Ctrl + Alt + Shift + Q para salir limpiamente y tu barra de tareas original de Windows 11 reaparece al instante tal como la tenías. También se incluye un acceso directo llamado «Restaurar barra de tareas de Windows» en el Menú Inicio y un desinstalador completo.',
    qEn: 'How do I return to my normal Windows desktop anytime?',
    aEn: 'Press Ctrl + Alt + Shift + Q anytime for a clean exit and your original Windows 11 taskbar returns immediately exactly as you left it. The installer also adds a “Restore Windows taskbar” shortcut and a clean uninstaller.',
  },
  {
    id: 'admin',
    qEs: '¿Necesito permisos de administrador o modifica archivos del sistema?',
    aEs: 'No. El instalador instala todo en tu carpeta de usuario (%LOCALAPPDATA%\\LoomDesktop) sin pedir permisos de administrador (UAC), nunca modifica archivos de Windows y no inyecta código en otras aplicaciones.',
    qEn: 'Does it require admin rights or modify Windows system files?',
    aEn: 'No. Setup installs per-user into %LOCALAPPDATA%\\LoomDesktop with zero UAC prompts, never patches Windows system files, and injects zero DLLs into other apps.',
  },
  {
    id: 'gaming',
    qEs: '¿Afecta el rendimiento o los FPS cuando juego?',
    aEs: 'No. Al abrir cualquier juego en pantalla completa (exclusiva o ventana sin bordes), LoomDesktop se oculta, pausa sus animaciones y devuelve todos los atajos al juego. También cuenta con un botón de Modo Juego para reducir animaciones manualmente.',
    qEn: 'Will it impact FPS or performance while gaming?',
    aEn: 'No. As soon as a game enters exclusive or borderless fullscreen, LoomDesktop hides, pauses animations, and yields all shortcuts to the game. You can also toggle Game Mode manually anytime.',
  },
  {
    id: 'startallback',
    qEs: '¿Es compatible con StartAllBack u otros modificadores de barra?',
    aEs: 'Si tienes StartAllBack instalado, debes deshabilitarlo o desinstalarlo antes de usar LoomDesktop para evitar conflictos con la barra de tareas y el menú Inicio. El propio instalador detecta StartAllBack automáticamente y te avisa.',
    qEn: 'Is it compatible with StartAllBack or other taskbar patchers?',
    aEn: 'If you have StartAllBack installed, disable or uninstall it before running LoomDesktop to prevent taskbar and Start menu conflicts. The installer detects StartAllBack automatically and alerts you.',
  },
  {
    id: 'updates',
    qEs: '¿Tengo que volver a esta web cada vez que salga una actualización?',
    aEs: 'No. Desde la versión 1.7.0, LoomDesktop busca versiones nuevas en GitHub automáticamente, verifica la integridad del archivo y se actualiza solo conservando todos tus colores, widgets, fuentes y aplicaciones fijadas.',
    qEn: 'Do I have to return to this site for every new release?',
    aEn: 'No. Since v1.7.0, LoomDesktop checks GitHub automatically, verifies file integrity, and updates itself while keeping all your colors, widgets, fonts, and pinned apps intact.',
  },
];

export const SHORTCUTS: ShortcutItem[] = [
  {
    keys: ['Alt', 'Space'],
    es: 'Abrir buscador rápido / Spotlight (también Win+Q y Win+S)',
    en: 'Open quick launcher / Spotlight (also Win+Q and Win+S)',
    group: 'focus',
  },
  {
    keys: ['Alt', 'Tab'],
    es: 'Cambiar de ventana con miniaturas en vivo',
    en: 'Switch windows with live GPU thumbnails',
    group: 'focus',
  },
  {
    keys: ['Win'],
    es: 'Abrir el Menú Inicio de Loom',
    en: 'Open Loom Start Menu',
    group: 'focus',
  },
  {
    keys: ['Win', 'Space'],
    es: 'Cambiar idioma del teclado con aviso animado',
    en: 'Switch keyboard language with animated status pill',
    group: 'focus',
  },
  {
    keys: ['Win', 'Alt', 'A'],
    es: 'Panel izquierdo (IA, Imágenes, Notas, Calc, Portapapeles, Pomodoro)',
    en: 'Left panel (AI, Images, Notes, Calc, Clipboard, Pomodoro)',
    group: 'panels',
  },
  {
    keys: ['Win', 'Alt', 'N'],
    es: 'Panel derecho (Wi-Fi, Bluetooth, volumen por app, notificaciones)',
    en: 'Right panel (Wi-Fi, Bluetooth, per-app volume, notifications)',
    group: 'panels',
  },
  {
    keys: ['Ctrl', 'Win', 'Shift', 'W'],
    es: 'Abrir carrusel de fondos de pantalla',
    en: 'Open wallpaper carousel',
    group: 'panels',
  },
  {
    keys: ['Win', 'Alt', 'I'],
    es: 'Abrir configuración y personalización de Loom',
    en: 'Open Loom Settings & customization',
    group: 'system',
  },
  {
    keys: ['Ctrl', 'Win', 'Shift', 'D'],
    es: 'Alternar modo oscuro / claro al instante',
    en: 'Toggle dark / light mode instantaneously',
    group: 'system',
  },
  {
    keys: ['Alt', 'F4'],
    es: 'Abrir menú de energía centrado (en el escritorio)',
    en: 'Open centered Power Menu (on desktop)',
    group: 'system',
  },
  {
    keys: ['Ctrl', 'Alt', 'Shift', 'Q'],
    es: 'Salir limpiamente y restaurar la barra de tareas de Windows',
    en: 'Clean exit and restore standard Windows taskbar',
    group: 'system',
  },
];
