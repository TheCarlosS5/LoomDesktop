export type Lang = 'es' | 'en';
export type ThemePreset = 'forest-gold' | 'glass-dark' | 'm3e-light';
export type HctSeed = 'forest-gold' | 'loom-indigo' | 'amethyst' | 'sapphire' | 'bronze';

export interface SeedOption {
  id: HctSeed;
  swatch: string;
  ringBg: string;
  labelEs: string;
  labelEn: string;
}

export const HCT_SEEDS: SeedOption[] = [
  { id: 'forest-gold', swatch: '#E0B866', ringBg: '#0B1A14', labelEs: 'Bosque & Oro', labelEn: 'Forest & Gold' },
  { id: 'loom-indigo', swatch: '#B4C5FF', ringBg: '#0B1022', labelEs: 'Índigo Logo', labelEn: 'Logo Indigo' },
  { id: 'amethyst', swatch: '#CFB6FF', ringBg: '#160E28', labelEs: 'Amatista', labelEn: 'Amethyst' },
  { id: 'sapphire', swatch: '#82C8FF', ringBg: '#081524', labelEs: 'Zafiro', labelEn: 'Sapphire' },
  { id: 'bronze', swatch: '#E8B08E', ringBg: '#1A130F', labelEs: 'Bronce', labelEn: 'Bronze' },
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
  tag: 'M3E' | 'macOS Glass' | 'Sistema';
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
    nav: {
      compare: 'Estilos',
      experience: 'Funciones',
      gallery: 'Galería',
      faq: 'Preguntas',
      download: 'Descarga',
      cta: 'Descargar gratis',
    },
    themes: {
      'forest-gold': 'Bosque',
      'glass-dark': 'Glass',
      'm3e-light': 'Marfil',
    },
    hero: {
      title: 'Tu escritorio. Tus reglas.',
      thumbValue: '30–55 MB',
      thumbSub: 'Ligero · Nativo',
      description:
        'Dale una nueva personalidad a Windows 11 con diseños únicos, animaciones fluidas y colores que se adaptan a tu fondo — sin sobrecargar tu PC.',
      btnPrimary: 'Descargar gratis',
      btnSecondary: 'Ver demostración',
      surfaceTabs: [
        { id: 'm3e', label: 'Material 3', src: './media/desktop-osd.png' },
        { id: 'glass', label: 'Liquid Glass', src: './media/macos-control-center.png' },
        { id: 'hub', label: 'Hub Superior', src: './media/top-hub.png' },
        { id: 'spot', label: 'Buscador', src: './media/macos-spotlight.png' },
      ],
      sandbox: {
        styles: [
          { id: 'continuous', label: 'Continua' },
          { id: 'floating', label: 'Flotante' },
          { id: 'pills', label: 'Píldoras' },
        ],
        colorLabel: 'Colores',
        idleHint: 'Prueba un color, cambia la barra superior o pulsa un icono del Dock',
        mobileHint: 'Toca un color o un icono del Dock para probarlo',
        osdSeed: 'Colores adaptados',
        osdBar: 'Estilo de barra',
        osdApp: 'Animación fluida',
      },
      productLive: 'Gratis · Windows 11',
      productCached: 'Gratis · Windows 11',
      productVerified: 'Sin permisos de administrador',
      productSetup: 'Descargar .exe',
      productPortable: 'ZIP',
    },
    compareSection: {
      heading: 'Dos estilos. Infinitas posibilidades.',
      sub: 'Alterna en un clic entre Material 3 Expressive y macOS Liquid Glass sobre el mismo Windows 11. Arrastra la cortina para ver el cambio real, sin reiniciar ni cerrar tus ventanas.',
      leftLabel: 'Material 3 Expressive',
      rightLabel: 'macOS / iOS Liquid Glass',
      dragHint: 'Arrastra la cortina o usa ← →',
    },
    experienceSection: {
      heading: 'Descubre todo lo que puedes hacer.',
      sub: 'Cada detalle está diseñado para que tu escritorio se sienta personal, rápido y cómodo en el uso diario.',
    },
    gallerySection: {
      heading: 'Mira cómo puede verse tu Windows 11.',
      sub: 'Capturas reales tomadas directamente en Windows 11, sin retoques. Haz clic en cualquiera para verla a pantalla completa.',
      filters: {
        all: 'Todas',
        m3e: 'Material 3',
        glass: 'Liquid Glass',
        system: 'Sistema',
      },
      expand: 'Ver en grande',
    },
    performanceSection: {
      heading: 'Bonito por fuera. Ligero por dentro.',
      sub: 'LoomDesktop no usa navegadores ocultos ni capas pesadas: tu PC sigue respondiendo igual de rápido al trabajar, estudiar o jugar.',
      disclaimer:
        'Medido en el Administrador de tareas de Windows 11 x64 en reposo con la barra, el dock y widgets activos; el consumo sube solo durante animaciones activas.',
      metrics: [
        { label: 'En reposo', value: '0.0% CPU', note: 'Consumo mínimo cuando no animas' },
        { label: 'Memoria RAM', value: '30–55 MB', note: 'Una fracción de una pestaña web' },
        { label: 'Al encender', value: '< 400 ms', note: 'Arranque casi instantáneo' },
        { label: 'Tipografía', value: '21 fuentes', note: 'Incluidas y listas sin reiniciar' },
        { label: 'En juegos', value: 'Auto-pausa', note: 'Se aparta en pantalla completa' },
      ],
    },
    faqSection: {
      heading: 'Preguntas frecuentes antes de instalar.',
      sub: 'Todo lo que conviene saber sobre seguridad, juegos y cómo volver a tu Windows de siempre.',
    },
    downloadSection: {
      heading: 'Descarga gratis para Windows 11.',
      sub: 'Instalación rápida en menos de un minuto, directamente desde los servidores de GitHub. Sin cuenta, sin publicidad y 100% código abierto.',
      steps: [
        'Descarga el instalador para Windows 11 (64 bits).',
        'Ejecútalo sin permisos de administrador y elige tu estilo.',
        '¿Quieres volver a tu barra de Windows? Pulsa Ctrl + Alt + Shift + Q.',
      ],
      installerTitle: 'Instalador recomendado para Windows 11',
      installerMeta:
        'Asistente en español e inglés · No pide permisos de administrador · Incluye actualizaciones automáticas',
      installerBtn: 'Descargar gratis (.exe)',
      portableTitle: 'Versión portátil (.zip)',
      portableMeta:
        'Sin instalación: descomprime donde quieras y abre loom-host.exe',
      portableBtn: 'Descargar portátil (.zip)',
      warningTitle: '¿Usas StartAllBack?',
      warningBody:
        'Deshabilítalo antes de probar LoomDesktop para evitar conflictos con la barra de tareas y el menú Inicio.',
      recoveryTitle: 'Siempre reversible:',
      recoveryBody:
        'si cierras Loom con Ctrl + Alt + Shift + Q o lo desinstalas, tu barra de tareas original de Windows vuelve intacta.',
      published: 'Actualizado',
      downloadsCount: 'descargas',
    },
    devSection: {
      heading: 'Para desarrolladores y usuarios avanzados.',
      sub: 'Escrito desde cero en C++20, Direct2D 1.3, DirectWrite y DirectComposition bajo licencia MIT. Sin Electron, sin QML, sin WebView y sin inyección de DLLs.',
      techSpecs: [
        { label: 'Motor gráfico', value: 'C++20 · Direct2D 1.3 · DirectComposition (CRT estático)' },
        { label: 'Notificaciones y sistema', value: 'Win32 / WinRT · wpndatabase.db solo lectura sin MSIX' },
        { label: 'Color y layout', value: 'Material Color Utilities (HCT) + Meta Yoga' },
        { label: 'Actualizador', value: 'Verificación obligatoria SHA-256 + rescate automático en loom-host' },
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
      sourceRepo: 'Explorar repositorio en GitHub',
      docsGuide: 'Guía de usuario',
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
    nav: {
      compare: 'Styles',
      experience: 'Features',
      gallery: 'Gallery',
      faq: 'FAQ',
      download: 'Download',
      cta: 'Free download',
    },
    themes: {
      'forest-gold': 'Forest',
      'glass-dark': 'Glass',
      'm3e-light': 'Ivory',
    },
    hero: {
      title: 'Your desktop. Your rules.',
      thumbValue: '30–55 MB',
      thumbSub: 'Fast · Native',
      description:
        'Give Windows 11 a fresh personality with two complete visual styles, smooth animations, and colors that adapt to your wallpaper—without slowing down your PC.',
      btnPrimary: 'Free download',
      btnSecondary: 'See it in action',
      surfaceTabs: [
        { id: 'm3e', label: 'Material 3', src: './media/desktop-osd.png' },
        { id: 'glass', label: 'Liquid Glass', src: './media/macos-control-center.png' },
        { id: 'hub', label: 'Top Hub', src: './media/top-hub.png' },
        { id: 'spot', label: 'Spotlight', src: './media/macos-spotlight.png' },
      ],
      sandbox: {
        styles: [
          { id: 'continuous', label: 'Full bar' },
          { id: 'floating', label: 'Floating' },
          { id: 'pills', label: 'Islands' },
        ],
        colorLabel: 'Colors',
        idleHint: 'Pick a wallpaper color, switch the top bar, or click any Dock icon',
        mobileHint: 'Tap a color or a Dock icon to try it live',
        osdSeed: 'Colors updated',
        osdBar: 'Bar style',
        osdApp: 'Smooth launch',
      },
      productLive: 'Free · Windows 11',
      productCached: 'Free · Windows 11',
      productVerified: 'No admin rights required',
      productSetup: 'Download .exe',
      productPortable: 'ZIP',
    },
    compareSection: {
      heading: 'Two styles. Endless looks.',
      sub: 'Switch between Material 3 Expressive and macOS Liquid Glass in one click on the exact same Windows 11 desktop. Drag the curtain to compare live—no restarts needed.',
      leftLabel: 'Material 3 Expressive',
      rightLabel: 'macOS / iOS Liquid Glass',
      dragHint: 'Drag the divider or use ← →',
    },
    experienceSection: {
      heading: 'Everything you can customize.',
      sub: 'Built to make your daily desktop feel personal, fluid, and effortless from the first minute.',
    },
    gallerySection: {
      heading: 'See how your Windows 11 can look.',
      sub: 'Real unretouched captures taken directly on Windows 11. Click any view to inspect full screen.',
      filters: {
        all: 'All',
        m3e: 'Material 3',
        glass: 'Liquid Glass',
        system: 'System',
      },
      expand: 'Full screen',
    },
    performanceSection: {
      heading: 'Expressive outside. Featherweight inside.',
      sub: 'No hidden browsers or bloated overlays—your PC stays just as snappy whether you are working, studying, or gaming.',
      disclaimer:
        'Observed in Windows 11 x64 Task Manager at idle with top bar, dock, and desktop widgets active; usage rises only while animations are actively playing.',
      metrics: [
        { label: 'At idle', value: '0.0% CPU', note: 'Minimal background footprint' },
        { label: 'Memory', value: '30–55 MB', note: 'Less than a single browser tab' },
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
      sub: 'Set up in under a minute straight from GitHub servers. No account, no ads, and 100% open source.',
      steps: [
        'Download the Windows 11 (64-bit) installer.',
        'Run it without admin prompts and pick your favorite style.',
        'Want your default Windows taskbar back? Press Ctrl + Alt + Shift + Q.',
      ],
      installerTitle: 'Recommended Windows 11 installer',
      installerMeta:
        'English & Spanish setup · No admin rights required · Automatic background updates',
      installerBtn: 'Download free (.exe)',
      portableTitle: 'Portable version (.zip)',
      portableMeta: 'No setup needed: unzip anywhere and run loom-host.exe',
      portableBtn: 'Download portable (.zip)',
      warningTitle: 'Using StartAllBack?',
      warningBody:
        'Disable it before launching LoomDesktop to avoid conflicts with the taskbar and Start menu.',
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
      docsGuide: 'User Guide',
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
    titleEs: 'Personalización total en vivo',
    titleEn: 'Complete live customization',
    summaryEs:
      'Tus colores se adaptan automáticamente al fondo de pantalla que elijas. Cambia entre 21 fuentes integradas, edita tu barra superior arrastrando módulos y ordena widgets con rejilla magnética.',
    summaryEn:
      'Colors automatically adapt to any wallpaper you set. Switch between 21 bundled fonts, drag-reorder top bar modules live, and arrange desktop widgets on a snap grid.',
    highlightsEs: [
      'Colores dinámicos extraídos de tu fondo de pantalla o 12 tonos fijos',
      'Barra superior en 3 estilos: Continua, Flotante o Píldoras separadas',
      '10 estilos de reloj, clima, música, fotos animadas (GIF) y calendario en tu escritorio',
    ],
    highlightsEn: [
      'Dynamic colors extracted from your wallpaper or 12 curated fixed accents',
      '3 top bar layouts: Continuous, Floating capsule, or detached Pill islands',
      '10 clock styles, weather, music, animated GIF frames, and calendar widgets',
    ],
    image: './media/settings-presets.png',
    plateNoteEs: 'Todos los cambios se aplican al instante sin reiniciar',
    plateNoteEn: 'Every change applies immediately without restarting',
  },
  {
    id: 'animations',
    titleEs: 'Animaciones fluidas y Dock interactivo',
    titleEn: 'Fluid animations & responsive Dock',
    summaryEs:
      'Abrir, cerrar y minimizar ventanas se siente vivo: cada aplicación se recoge hacia su icono exacto en el Dock con un rebote físico sutil y vista previa en vivo al pasar el ratón.',
    summaryEn:
      'Opening, closing, and minimizing windows feels natural: every app glides directly into its Dock icon with subtle spring bounce and live hover previews.',
    highlightsEs: [
      '4 estilos de animación: Android moderno, Lámpara Mágica estilo macOS, Elástico y Hyprland',
      'Reordena aplicaciones arrastrándolas directamente en el Dock',
      'Oculta el Dock automáticamente o fíjalo reservando espacio limpio',
    ],
    highlightsEn: [
      '4 animation styles: modern Android morph, macOS Magic Lamp, Elastic, and Hyprland',
      'Reorder pinned and open apps by dragging directly on the Dock',
      'Auto-hide the Dock smoothly or pin it cleanly along the bottom edge',
    ],
    image: './media/macos-pills.png',
    plateNoteEs: 'Barra superior en píldoras y Dock en modo Liquid Glass',
    plateNoteEn: 'Detached pill islands top bar and Liquid Glass Dock',
  },
  {
    id: 'productivity',
    titleEs: 'Encuentra todo y controla tu música en un clic',
    titleEn: 'Find everything & control music in one click',
    summaryEs:
      'Pulsa Alt + Espacio para abrir aplicaciones o resolver cálculos al instante. Abre el Hub superior para ver letras sincronizadas en vivo, o desliza los paneles laterales para notas, IA y ajustes rápidos.',
    summaryEn:
      'Press Alt + Space to launch apps or solve calculations instantly. Open the Top Hub for live synced song lyrics, or pull open the side panels for notes, AI, and quick controls.',
    highlightsEs: [
      'Buscador instantáneo con apps, calculadora, comandos y cambio rápido de ventanas (Alt + Tab)',
      'Panel izquierdo con Gemini IA, buscador de fondos HD, notas rápidas, portapapeles y temporizador',
      'Panel derecho con Wi-Fi, Bluetooth, volumen por aplicación y notificaciones flotantes descartables',
    ],
    highlightsEn: [
      'Instant launcher with apps, calculator, commands, and live-thumbnail Alt + Tab',
      'Left toolkit with Gemini AI, HD wallpaper finder, quick notes, clipboard & Pomodoro',
      'Right Control Center with Wi-Fi, Bluetooth, per-app volume, and swipeable notifications',
    ],
    image: './media/top-hub.png',
    plateNoteEs: 'Hub superior con reloj, calendario, música con letras y GIF personalizable',
    plateNoteEn: 'Top Hub with clock, calendar, synced lyrics, and customizable GIF card',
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
    plateNoteEs: 'Pantalla de energía centrada al pulsar Alt + F4 en el escritorio',
    plateNoteEn: 'Centered Power Overlay via Alt + F4 on the desktop',
  },
];

export const GALLERY_ITEMS: GalleryItem[] = [
  {
    id: 'desktop-osd',
    src: './media/desktop-osd.png',
    shortEs: 'Escritorio M3E',
    shortEn: 'M3E Desktop',
    titleEs: 'Escritorio Material 3 y avisos elegantes',
    titleEn: 'Material 3 Desktop & sleek status pills',
    captionEs: 'Barra superior adaptable, Dock limpio, reloj de escritorio y avisos retráctiles al activar teclas o Wi-Fi.',
    captionEn: 'Adaptive top bar, clean Dock, desktop clock widget, and retractable status pills.',
    tag: 'M3E',
  },
  {
    id: 'macos-cc',
    src: './media/macos-control-center.png',
    shortEs: 'Control Center',
    shortEn: 'Control Center',
    titleEs: 'Centro de Control estilo macOS / iOS',
    titleEn: 'macOS / iOS style Control Center',
    captionEs: 'Brillo, volumen por app, Wi-Fi, Bluetooth, calendario y notificaciones en un panel traslúcido.',
    captionEn: 'Brightness, per-app volume, Wi-Fi, Bluetooth, calendar, and notifications in one sleek panel.',
    tag: 'macOS Glass',
  },
  {
    id: 'top-hub',
    src: './media/top-hub.png',
    shortEs: 'Hub Superior',
    shortEn: 'Top Hub',
    titleEs: 'Hub superior con música, calendario y tu GIF',
    titleEn: 'Top Hub with music, calendar & custom GIF',
    captionEs: 'Desplegable desde el reloj con calendario, estado de tu equipo, letras sincronizadas y tu imagen animada.',
    captionEn: 'Drop-down panel from the clock featuring calendar, system stats, live lyrics, and custom GIF art.',
    tag: 'M3E',
  },
  {
    id: 'macos-spotlight',
    src: './media/macos-spotlight.png',
    shortEs: 'Buscador',
    shortEn: 'Spotlight',
    titleEs: 'Buscador rápido (Alt + Espacio)',
    titleEn: 'Quick Launcher (Alt + Space)',
    captionEs: 'Abre cualquier programa, haz operaciones matemáticas o ejecuta acciones sin tocar el ratón.',
    captionEn: 'Launch any app, compute math on the fly, or trigger quick desktop actions without touching the mouse.',
    tag: 'macOS Glass',
  },
  {
    id: 'macos-pills',
    src: './media/macos-pills.png',
    shortEs: 'Barra Píldoras',
    shortEn: 'Pill Islands',
    titleEs: 'Barra superior en píldoras editables',
    titleEn: 'Editable Pill Islands bar',
    captionEs: 'Islas separadas y ligeras que puedes arrastrar para ordenar u ocultar según lo que uses.',
    captionEn: 'Detached lightweight islands you can drag to reorder or hide anytime.',
    tag: 'macOS Glass',
  },
  {
    id: 'macos-settings',
    src: './media/macos-settings.png',
    shortEs: 'Ajustes Glass',
    shortEn: 'Glass Settings',
    titleEs: 'Ajustes del sistema en modo Liquid Glass',
    titleEn: 'System Settings in Liquid Glass mode',
    captionEs: 'Configura transparencia, colores, fuentes, Dock y notificaciones viendo cada cambio al momento.',
    captionEn: 'Tune transparency, colors, fonts, Dock, and notifications with instant live preview.',
    tag: 'macOS Glass',
  },
  {
    id: 'power-overlay',
    src: './media/power-overlay.png',
    shortEs: 'Energía',
    shortEn: 'Power Menu',
    titleEs: 'Menú de energía centrado (Alt + F4)',
    titleEn: 'Centered Power Menu (Alt + F4)',
    captionEs: 'Bloquear, suspender, reiniciar, apagar o cerrar sesión desde una vista limpia en el centro.',
    captionEn: 'Lock, sleep, restart, shut down, or sign out from a clean centered overlay.',
    tag: 'Sistema',
  },
  {
    id: 'wallpaper-carousel',
    src: './media/wallpaper-carousel.png',
    shortEs: 'Fondos HD',
    shortEn: 'Wallpapers',
    titleEs: 'Carrusel de fondos de pantalla',
    titleEn: 'Wallpaper Carousel',
    captionEs: 'Explora tu carpeta local o descubre fondos HD online; los colores de todo tu escritorio cambian al instante.',
    captionEn: 'Browse local folders or discover HD wallpapers online while your entire desktop palette adapts automatically.',
    tag: 'Sistema',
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
