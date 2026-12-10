export type Lang = 'es' | 'en';
export type ThemePreset = 'm3e-dark' | 'glass-dark' | 'm3e-light';
export type HctSeed = 'indigo' | 'jade' | 'terracotta' | 'amber' | 'mono';

export interface SeedOption {
  id: HctSeed;
  swatch: string;
  labelEs: string;
  labelEn: string;
}

export const HCT_SEEDS: SeedOption[] = [
  { id: 'indigo', swatch: '#B4C5FF', labelEs: 'Índigo Loom', labelEn: 'Loom Indigo' },
  { id: 'jade', swatch: '#7DE2C3', labelEs: 'Jade', labelEn: 'Jade' },
  { id: 'terracotta', swatch: '#F5B19C', labelEs: 'Ocaso', labelEn: 'Sunset' },
  { id: 'amber', swatch: '#F2CE7E', labelEs: 'Ámbar', labelEn: 'Amber' },
  { id: 'mono', swatch: '#E0E2EA', labelEs: 'Monocromo', labelEn: 'Mono' },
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
  spec: string;
}

export interface SubsystemEntry {
  id: string;
  module: string;
  titleEs: string;
  titleEn: string;
  summaryEs: string;
  summaryEn: string;
  specsEs: string[];
  specsEn: string[];
  image: string;
  plateNoteEs: string;
  plateNoteEn: string;
}

export const COPY = {
  es: {
    nav: {
      compare: 'Presets',
      subsystems: 'Arquitectura',
      gallery: 'Capturas',
      shortcuts: 'Atajos',
      download: 'Descarga',
      cta: 'Descargar',
    },
    themes: {
      'm3e-dark': 'M3E',
      'glass-dark': 'Liquid Glass',
      'm3e-light': 'Claro',
    },
    hero: {
      title: 'Windows 11, escrito en C++20.',
      thumbValue: '0.0% CPU',
      thumbSub: 'D2D 1.3 · DComp',
      description:
        'Un shell nativo sin Electron ni WebView. Alterna entre Material 3 Expressive y macOS Liquid Glass en un clic, con paletas HCT extraídas de tu fondo.',
      btnPrimary: 'Descargar Setup',
      btnSecondary: 'Código fuente',
      surfaceTabs: [
        { id: 'm3e', label: 'M3E', src: './media/desktop-osd.png' },
        { id: 'glass', label: 'Glass', src: './media/macos-control-center.png' },
        { id: 'hub', label: 'TopHub', src: './media/top-hub.png' },
        { id: 'spot', label: 'Spotlight', src: './media/macos-spotlight.png' },
      ],
      sandbox: {
        barLabel: 'ii_bar en vivo',
        styles: [
          { id: 'continuous', label: 'Continua' },
          { id: 'floating', label: 'Flotante' },
          { id: 'pills', label: 'Píldoras' },
        ],
        hctLabel: 'Color HCT (recolorea esta web)',
        osdSeed: 'Paleta HCT aplicada',
        osdBar: 'Estilo de barra',
        osdApp: 'Ventana lanzada · WindowFX',
      },
      productLive: 'GitHub · En vivo',
      productCached: 'GitHub Releases',
      productVerified: 'SHA-256 · Sin UAC',
      productSetup: 'Setup .exe',
      productPortable: 'ZIP',
    },
    ledger: [
      { label: 'CPU en reposo', value: '0.0%', note: 'Bucle pasivo GetMessageW' },
      { label: 'RAM residente', value: '30–55 MB', note: 'Sin runtimes JS ni QML' },
      { label: 'Arranque en frío', value: '< 400 ms', note: 'Binario C++20 · CRT estático' },
      { label: 'Tipografía', value: '21 fuentes', note: 'OFL · cambio en vivo' },
      { label: 'Actualizaciones', value: 'SHA-256', note: 'Automáticas desde v1.7' },
    ],
    compareSection: {
      heading: 'Un ejecutable. Dos lenguajes visuales.',
      sub: 'Arrastra la cortina sobre capturas reales del mismo escritorio Windows 11. Sin reiniciar Explorer ni cerrar tus aplicaciones.',
      leftLabel: 'Material 3 Expressive',
      rightLabel: 'macOS / iOS Liquid Glass',
      dragHint: 'Arrastra o usa las flechas ← →',
    },
    subsystemsSection: {
      heading: 'Construido sobre Win32 y DirectComposition.',
      sub: 'Sin inyección de DLLs en otros procesos. Cada subsistema libera su superficie GPU al cerrarse.',
    },
    gallerySection: {
      heading: 'Capturas sin retoques en Windows 11.',
      sub: 'Ocho vistas reales del shell compilado en C++20. Haz clic para inspeccionar a pantalla completa.',
      filters: {
        all: 'Todas',
        m3e: 'M3E',
        glass: 'macOS Glass',
        system: 'Sistema',
      },
      expand: 'Ampliar captura',
    },
    shortcutsSection: {
      heading: 'Pensado para el teclado.',
      sub: 'Conserva los atajos propios de Windows (Win+E, Win+D, Win+L) y se pausa automáticamente cuando entras a un juego en pantalla completa.',
      groups: {
        focus: 'Navegación y foco',
        panels: 'Paneles y fondo',
        system: 'Sistema y rescate',
      },
    },
    downloadSection: {
      heading: 'Descarga directa desde GitHub.',
      sub: 'Binarios compilados en GitHub Actions con CRT estático (no requiere VC++ Redistributable). Desde la v1.7.0, Loom busca, verifica por SHA-256 e instala sus actualizaciones solo.',
      installerTitle: 'Instalador por usuario (recomendado)',
      installerMeta: 'Sin permisos de administrador · %LOCALAPPDATA%\\LoomDesktop · Detecta StartAllBack',
      installerBtn: 'Descargar Setup',
      portableTitle: 'Archivo portátil (.zip)',
      portableMeta: 'Descomprime y ejecuta loom-host.exe · Incluye 21 fuentes y auto-actualizador',
      portableBtn: 'Descargar Portable',
      checksumLabel: 'Verificación SHA-256',
      checksumLink: 'SHA256SUMS.txt',
      copied: 'Copiado',
      copy: 'Copiar',
      warningTitle: 'StartAllBack:',
      warningBody:
        'deshabilítalo antes de usar LoomDesktop para evitar conflictos con la barra de tareas y el menú Inicio.',
      recoveryTitle: 'Restauración garantizada:',
      recoveryBody:
        'pulsa Ctrl + Alt + Shift + Q en cualquier momento para salir limpiamente y restaurar la barra de Windows.',
      changelogHeading: 'Últimas publicaciones en GitHub',
      allReleases: 'Todas las releases',
      downloadsCount: 'descargas',
      published: 'Publicado',
    },
    footer: {
      tagline: 'C++20 · Direct2D 1.3 · DirectComposition · Licencia MIT',
      guide: 'Guía de uso',
      changelog: 'Changelog',
      architecture: 'Arquitectura',
      releases: 'GitHub Releases',
    },
  },
  en: {
    nav: {
      compare: 'Presets',
      subsystems: 'Architecture',
      gallery: 'Captures',
      shortcuts: 'Shortcuts',
      download: 'Download',
      cta: 'Download',
    },
    themes: {
      'm3e-dark': 'M3E',
      'glass-dark': 'Liquid Glass',
      'm3e-light': 'Light',
    },
    hero: {
      title: 'Windows 11, written in C++20.',
      thumbValue: '0.0% CPU',
      thumbSub: 'D2D 1.3 · DComp',
      description:
        'A native desktop shell with zero Electron or WebView. Switch between Material 3 Expressive and macOS Liquid Glass in one click, tinted dynamically from your wallpaper via HCT.',
      btnPrimary: 'Download Setup',
      btnSecondary: 'Source code',
      surfaceTabs: [
        { id: 'm3e', label: 'M3E', src: './media/desktop-osd.png' },
        { id: 'glass', label: 'Glass', src: './media/macos-control-center.png' },
        { id: 'hub', label: 'TopHub', src: './media/top-hub.png' },
        { id: 'spot', label: 'Spotlight', src: './media/macos-spotlight.png' },
      ],
      sandbox: {
        barLabel: 'Live ii_bar',
        styles: [
          { id: 'continuous', label: 'Continuous' },
          { id: 'floating', label: 'Floating' },
          { id: 'pills', label: 'Pills' },
        ],
        hctLabel: 'HCT Seed (recolors this site)',
        osdSeed: 'HCT palette applied',
        osdBar: 'Bar style',
        osdApp: 'App launched · WindowFX',
      },
      productLive: 'GitHub · Live',
      productCached: 'GitHub Releases',
      productVerified: 'SHA-256 · No UAC',
      productSetup: 'Setup .exe',
      productPortable: 'ZIP',
    },
    ledger: [
      { label: 'Idle CPU', value: '0.0%', note: 'Passive GetMessageW loop' },
      { label: 'Resident RAM', value: '30–55 MB', note: 'Zero JS or QML runtimes' },
      { label: 'Cold startup', value: '< 400 ms', note: 'C++20 binary · static CRT' },
      { label: 'Typography', value: '21 fonts', note: 'OFL · live switching' },
      { label: 'Updates', value: 'SHA-256', note: 'Automatic since v1.7' },
    ],
    compareSection: {
      heading: 'One binary. Two visual languages.',
      sub: 'Drag the divider across unretouched captures of the exact same Windows 11 desktop. Zero Explorer restarts, zero closed windows.',
      leftLabel: 'Material 3 Expressive',
      rightLabel: 'macOS / iOS Liquid Glass',
      dragHint: 'Drag or use ← → arrow keys',
    },
    subsystemsSection: {
      heading: 'Engineered directly on Win32 and DirectComposition.',
      sub: 'No DLL injection into third-party processes. Closed panels automatically release their GPU surfaces.',
    },
    gallerySection: {
      heading: 'Unretouched captures on Windows 11.',
      sub: 'Eight real views from the compiled C++20 shell. Click to inspect full screen.',
      filters: {
        all: 'All',
        m3e: 'M3E',
        glass: 'macOS Glass',
        system: 'System',
      },
      expand: 'Inspect capture',
    },
    shortcutsSection: {
      heading: 'Built for keyboard-first speed.',
      sub: 'Preserves native Windows bindings (Win+E, Win+D, Win+L) and pauses automatically whenever a fullscreen game takes focus.',
      groups: {
        focus: 'Navigation & focus',
        panels: 'Panels & wallpaper',
        system: 'System & recovery',
      },
    },
    downloadSection: {
      heading: 'Direct download from GitHub.',
      sub: 'Binaries built on GitHub Actions with static CRT (no VC++ Redistributable needed). Since v1.7.0, Loom fetches, SHA-256 verifies, and applies updates automatically.',
      installerTitle: 'Per-user installer (recommended)',
      installerMeta: 'Zero UAC prompts · %LOCALAPPDATA%\\LoomDesktop · StartAllBack check',
      installerBtn: 'Download Setup',
      portableTitle: 'Portable archive (.zip)',
      portableMeta: 'Extract anywhere and run loom-host.exe · Includes 21 fonts & auto-updater',
      portableBtn: 'Download Portable',
      checksumLabel: 'SHA-256 Verification',
      checksumLink: 'SHA256SUMS.txt',
      copied: 'Copied',
      copy: 'Copy',
      warningTitle: 'StartAllBack:',
      warningBody:
        'disable or uninstall it before running LoomDesktop to avoid taskbar and Start menu conflicts.',
      recoveryTitle: 'Guaranteed recovery:',
      recoveryBody:
        'press Ctrl + Alt + Shift + Q anytime for a clean exit that restores your standard Windows taskbar.',
      changelogHeading: 'Recent GitHub releases',
      allReleases: 'All releases',
      downloadsCount: 'downloads',
      published: 'Published',
    },
    footer: {
      tagline: 'C++20 · Direct2D 1.3 · DirectComposition · MIT License',
      guide: 'User Guide',
      changelog: 'Changelog',
      architecture: 'Architecture',
      releases: 'GitHub Releases',
    },
  },
} as const;

export const SUBSYSTEMS: SubsystemEntry[] = [
  {
    id: 'windowfx',
    module: 'window_fx.cpp · dock.cpp',
    titleEs: 'WindowFX acelerado por GPU y rebote físico en el Dock',
    titleEn: 'GPU-accelerated WindowFX & physical Dock bounce',
    summaryEs:
      'Capa DirectComposition click-through con ocultación instantánea (LWA_ALPHA = 0) y handoff en 2 frames. Anima abrir, cerrar, minimizar hacia el icono exacto del Dock y maximizar con 0% CPU en reposo.',
    summaryEn:
      'Click-through DirectComposition layer with instant cloaking and 2-frame handoff. Animates open, close, dock-targeted minimize, and maximize at 0% idle CPU.',
    specsEs: [
      '4 presets: Android squircle, macOS Genie de 72 tiras, M3E Elástico y Hyprland',
      'Rebote subamortiguado (SpringSpec 420 / 0.44) con squash-and-stretch sobre el icono',
      'Arrastre persistente en Dock, miniaturas DWM en vivo y pausa automática en Modo Juego',
    ],
    specsEn: [
      '4 presets: Android squircle morph, 72-strip macOS Genie, M3E Elastic & Hyprland',
      'Underdamped spring bounce (SpringSpec 420 / 0.44) with squash-and-stretch on Dock icons',
      'Persistent Dock drag reordering, live DWM thumbnails & automatic Game Mode pause',
    ],
    image: './media/settings-presets.png',
    plateNoteEs: 'Captura real · Configuración de estilos, paleta HCT y fuentes en vivo',
    plateNoteEn: 'Real capture · Live style presets, HCT palette & font switcher',
  },
  {
    id: 'bar-hub',
    module: 'ii_bar.cpp · top_hub.cpp',
    titleEs: 'Barra modular editable y TopHub con letras LRCLIB',
    titleEn: 'Editable modular bar & TopHub with synced LRCLIB lyrics',
    summaryEs:
      'Reserva oficial AppBar con 3 estilos (Continua, Flotante, Píldoras) y transparencia global (0%–70%). Arrastra módulos horizontalmente o haz clic derecho para ocultarlos en vivo.',
    summaryEn:
      'Official AppBar reservation with 3 visual styles (Continuous, Floating, Pills) and global transparency (0%–70%). Drag modules horizontally or right-click to toggle live.',
    specsEs: [
      'TopHub desplegable desde el reloj o música: Resumen, Música y Rendimiento (60 muestras)',
      'Letras sincronizadas en vivo (LRCLIB) a 60/120 fps + tarjeta GIF transparente personalizable',
      'Avisos OSD retráctiles estilo Dynamic Island para energía, Wi-Fi, Bluetooth y Bloq Mayús',
    ],
    specsEn: [
      'Drop-down TopHub from clock or media: Summary, Music & Performance (60-sample graph)',
      '60/120 fps live synced lyrics (LRCLIB) + customizable transparent GIF card',
      'Retractable Dynamic Island OSD pills for power, Wi-Fi, Bluetooth & Caps Lock',
    ],
    image: './media/top-hub.png',
    plateNoteEs: 'Captura real · TopHub M3E con telemetría y GIF personalizable',
    plateNoteEn: 'Real capture · M3E TopHub with live telemetry and custom GIF',
  },
  {
    id: 'spotlight',
    module: 'launcher.cpp · alt_tab.cpp',
    titleEs: 'Spotlight instantáneo, Alt+Tab GPU e Inicio propio',
    titleEn: 'Instant Spotlight, GPU Alt+Tab & native Start Menu',
    summaryEs:
      'Alt+Tab muestra miniaturas DWM en vivo sobre superficie WS_EX_NOACTIVATE inmune a fugas de Windows 11. Win+Q y Win+S abren directo el buscador con calculadora científica.',
    summaryEn:
      'Alt+Tab renders live DWM thumbnails on a WS_EX_NOACTIVATE surface immune to Windows 11 task-switcher leaks. Win+Q and Win+S route straight into Loom Spotlight.',
    specsEs: [
      'Prefijos en buscador: > apps, = calculadora científica, $ comandos, ? web y / acciones',
      'Historial MRU determinista con cambio de foco garantizado al soltar Alt',
      'Pantalla de energía centrada (Alt+F4 en escritorio) con atajos L · S · R · P · O',
    ],
    specsEn: [
      'Search prefixes: > apps, = scientific calc, $ shell commands, ? web & / Loom actions',
      'Deterministic MRU history with guaranteed foreground focus on Alt release',
      'Centered Power Overlay (Alt+F4 on desktop) with L · S · R · P · O shortcuts',
    ],
    image: './media/macos-spotlight.png',
    plateNoteEs: 'Captura real · Spotlight en modo macOS Liquid Glass',
    plateNoteEn: 'Real capture · Spotlight in macOS Liquid Glass mode',
  },
  {
    id: 'sidebars',
    module: 'notification_toasts.cpp · widgets.cpp',
    titleEs: 'Notificaciones Pixel, Paneles laterales y Widgets 24-DIP',
    titleEn: 'Pixel notifications, Sidebars & 24-DIP Desktop Widgets',
    summaryEs:
      'Captura en tiempo real el flujo de notificaciones de Windows 11 desde wpndatabase.db sin MSIX ni permisos de administrador, con tarjetas flotantes descartables al deslizar 1:1.',
    summaryEn:
      'Reads Windows 11 notifications live from wpndatabase.db with zero MSIX or admin rights, rendering spring-animated toasts with 1:1 horizontal swipe-to-dismiss.',
    specsEs: [
      'Panel izquierdo (Win+Alt+A): Gemini IA (clave cifrada DPAPI), Wallhaven/Konachan, Notas, Calc, Portapapeles y Pomodoro',
      'Panel derecho (Win+Alt+N): Wi-Fi, Bluetooth, Luz nocturna en vivo, mezclador por app e historial de notificaciones',
      'Widgets arrastrables con rejilla magnética de 24 DIP, 10 relojes (Nothing Dot, Albert Split, Cyber) y 4 sombras',
    ],
    specsEn: [
      'Left sidebar (Win+Alt+A): Gemini AI (DPAPI-encrypted), Wallhaven/Konachan, Notes, Calc, Clipboard & Pomodoro',
      'Right sidebar (Win+Alt+N): Wi-Fi, Bluetooth, live Night Light, per-app mixer & live notification history',
      'Draggable widgets with 24-DIP snap grid, 10 clocks (Nothing Dot, Albert Split, Cyber) & 4 shadow tiers',
    ],
    image: './media/macos-settings.png',
    plateNoteEs: 'Captura real · Ajustes de Loom con semáforos y controles nativos',
    plateNoteEn: 'Real capture · Loom Settings with native traffic lights & controls',
  },
];

export const GALLERY_ITEMS: GalleryItem[] = [
  {
    id: 'desktop-osd',
    src: './media/desktop-osd.png',
    shortEs: 'Escritorio M3E',
    shortEn: 'M3E Desktop',
    titleEs: 'Escritorio M3E y OSD retráctil',
    titleEn: 'M3E Desktop & Retractable OSD',
    captionEs: 'Barra superior M3E, dock flotante, reloj lateral y píldora OSD estilo iOS para Bloq Mayús.',
    captionEn: 'M3E top bar, floating dock, split desktop clock and retractable iOS-style Caps Lock pill.',
    tag: 'M3E',
    spec: 'ii_bar · M3E Dark · HCT Dynamic',
  },
  {
    id: 'macos-cc',
    src: './media/macos-control-center.png',
    shortEs: 'Control Center',
    shortEn: 'Control Center',
    titleEs: 'Centro de Control macOS / iOS Liquid Glass',
    titleEn: 'macOS / iOS Liquid Glass Control Center',
    captionEs: 'Barra de menú con app activa, deslizadores blancos tipo iOS, medallones azules y dock vítreo.',
    captionEn: 'Menu bar with active app title, crisp iOS sliders, blue medallions and Liquid Glass dock.',
    tag: 'macOS Glass',
    spec: 'Preset Glass · SidebarRight · DComp',
  },
  {
    id: 'top-hub',
    src: './media/top-hub.png',
    shortEs: 'TopHub M3E',
    shortEn: 'M3E TopHub',
    titleEs: 'Hub superior M3E (TopHub)',
    titleEn: 'M3E TopHub',
    captionEs: 'Resumen con reloj, calendario interactivo, telemetría CPU/RAM, letras LRCLIB y GIF transparente.',
    captionEn: 'Summary hub with clock, interactive calendar, CPU/RAM telemetry, LRCLIB lyrics & transparent GIF.',
    tag: 'M3E',
    spec: 'TopHub · 60/120 FPS Springs',
  },
  {
    id: 'macos-spotlight',
    src: './media/macos-spotlight.png',
    shortEs: 'Spotlight',
    shortEn: 'Spotlight',
    titleEs: 'Buscador Spotlight (Alt + Space)',
    titleEn: 'Spotlight Launcher (Alt + Space)',
    captionEs: 'Superficie en vidrio líquido con selección azul macOS, aplicaciones, comandos y calculadora.',
    captionEn: 'Liquid Glass surface with macOS blue highlight, instant app search, commands and calculator.',
    tag: 'macOS Glass',
    spec: 'Launcher · Win+Q / Alt+Space',
  },
  {
    id: 'macos-pills',
    src: './media/macos-pills.png',
    shortEs: 'Barra Píldoras',
    shortEn: 'Pill Islands',
    titleEs: 'Barra superior en Píldoras editables',
    titleEn: 'Editable Pill Islands Bar',
    captionEs: 'Islas traslúcidas separadas que puedes reordenar por arrastre u ocultar al instante.',
    captionEn: 'Detached translucent pill islands you can drag-reorder or hide in live edit mode.',
    tag: 'macOS Glass',
    spec: 'ii_bar · Pills Mode · AppBar',
  },
  {
    id: 'macos-settings',
    src: './media/macos-settings.png',
    shortEs: 'Ajustes Glass',
    shortEn: 'Glass Settings',
    titleEs: 'Ajustes del Sistema con semáforos',
    titleEn: 'System Settings with Traffic Lights',
    captionEs: 'Configuración propia en vivo con semáforos macOS, selectores segmentados e interruptores iOS.',
    captionEn: 'Live native settings window with macOS traffic lights, segmented controls & iOS switches.',
    tag: 'macOS Glass',
    spec: 'SettingsWindow · Live Apply',
  },
  {
    id: 'power-overlay',
    src: './media/power-overlay.png',
    shortEs: 'Energía Alt+F4',
    shortEn: 'Power Alt+F4',
    titleEs: 'Pantalla de energía (Alt + F4 en escritorio)',
    titleEn: 'Power Overlay (Alt + F4 on desktop)',
    captionEs: 'Cinco acciones táctiles centradas con muelles de hover y atajos directos L · S · R · P · O.',
    captionEn: 'Five centered actions with spring hover physics and L · S · R · P · O hotkeys.',
    tag: 'Sistema',
    spec: 'PowerOverlay · Desktop Hook',
  },
  {
    id: 'wallpaper-carousel',
    src: './media/wallpaper-carousel.png',
    shortEs: 'Fondos HD',
    shortEn: 'Wallpapers',
    titleEs: 'Carrusel de fondos (Ctrl + Win + Shift + W)',
    titleEn: 'Wallpaper Carousel (Ctrl + Win + Shift + W)',
    captionEs: 'Carpeta local, Konachan y Wallhaven HD con extracción automática de colores HCT.',
    captionEn: 'Local folder, Konachan & Wallhaven HD with automatic HCT color extraction.',
    tag: 'Sistema',
    spec: 'WallpaperCarousel · HCT Seed',
  },
];

export const SHORTCUTS: ShortcutItem[] = [
  {
    keys: ['Alt', 'Space'],
    es: 'Abrir Spotlight / buscador rápido (también Win+Q y Win+S)',
    en: 'Open Spotlight / quick launcher (also Win+Q and Win+S)',
    group: 'focus',
  },
  {
    keys: ['Alt', 'Tab'],
    es: 'Selector nativo de ventanas con miniaturas GPU en vivo',
    en: 'Native window switcher with live GPU thumbnails',
    group: 'focus',
  },
  {
    keys: ['Win'],
    es: 'Abrir Menú Inicio propio de Loom (vuelve al de Windows al salir)',
    en: 'Open Loom Start Menu (restores Windows Start on exit)',
    group: 'focus',
  },
  {
    keys: ['Win', 'Space'],
    es: 'Cambiar idioma de teclado con píldora OSD animada de Loom',
    en: 'Switch keyboard layout with Loom animated OSD pill',
    group: 'focus',
  },
  {
    keys: ['Win', 'Alt', 'A'],
    es: 'Panel izquierdo (Gemini IA, Imágenes, Notas, Calc, Portapapeles, Pomodoro)',
    en: 'Left sidebar (Gemini AI, Images, Notes, Calc, Clipboard, Pomodoro)',
    group: 'panels',
  },
  {
    keys: ['Win', 'Alt', 'N'],
    es: 'Panel derecho (Wi-Fi, Bluetooth, mezclador por app, notificaciones Pixel)',
    en: 'Right sidebar (Wi-Fi, Bluetooth, per-app mixer, Pixel notifications)',
    group: 'panels',
  },
  {
    keys: ['Ctrl', 'Win', 'Shift', 'W'],
    es: 'Carrusel de fondos de pantalla (local / Konachan / Wallhaven)',
    en: 'Wallpaper carousel (local / Konachan / Wallhaven)',
    group: 'panels',
  },
  {
    keys: ['Win', 'Alt', 'I'],
    es: 'Configuración y personalización en vivo de LoomDesktop',
    en: 'Open LoomDesktop live Settings & Customization',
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
    es: 'Pantalla centrada de energía en el escritorio (L · S · R · P · O)',
    en: 'Centered Power Overlay on desktop (L · S · R · P · O)',
    group: 'system',
  },
  {
    keys: ['Ctrl', 'Alt', 'Shift', 'Q'],
    es: 'Salir limpiamente y restaurar la barra de tareas de Windows',
    en: 'Clean exit and restore standard Windows taskbar',
    group: 'system',
  },
];
