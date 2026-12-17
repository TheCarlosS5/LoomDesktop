<div align="center">

![LoomDesktop — Material 3 Expressive Shell for Windows 11](web/public/media/banner.jpg)

<img src="web/public/media/logo.png" alt="LoomDesktop Logo" width="78" />

# LoomDesktop

**Entorno de escritorio nativo Material 3 Expressive & macOS/iOS Glass para Windows 11**  
Escrito desde cero en **C++20 · Direct2D 1.3 · DirectWrite · DirectComposition** — sin Electron, sin QML, sin WebView y sin runtimes externos.

[![Release](https://img.shields.io/github/v/release/TheCarlosS5/LoomDesktop?style=for-the-badge&color=8EA8FF&label=Release)](https://github.com/TheCarlosS5/LoomDesktop/releases/latest)
[![Platform](https://img.shields.io/badge/Windows%2011-x64-6750A4?style=for-the-badge&logo=windows11&logoColor=white)](https://github.com/TheCarlosS5/LoomDesktop/releases/latest)
[![C++20](https://img.shields.io/badge/C%2B%2B20-Native%20DComp-5B7CFA?style=for-the-badge&logo=cplusplus&logoColor=white)](#arquitectura-y-rendimiento)
[![License: MIT](https://img.shields.io/badge/License-MIT-B4C5FF?style=for-the-badge)](LICENSE)

[Descargar la última versión](https://github.com/TheCarlosS5/LoomDesktop/releases/latest) · [Novedades](CHANGELOG.md) · [Anuncio](docs/media/loomdesktop-anuncio.mp4) · [Galería](#-capturas) · [Atajos](#-atajos-de-teclado) · [Compilar](#-compilar-desde-el-código-fuente) · [Guía de uso](docs/GUIA.md)

<br />

[![Cambia el fondo y LoomDesktop toma sus colores](docs/media/anuncio-preview.gif)](docs/media/loomdesktop-anuncio.mp4)

**[▶ Ver el anuncio completo (22 s, con sonido)](docs/media/loomdesktop-anuncio.mp4)**

</div>

---

> [!NOTE]
> **LoomDesktop** evoluciona a partir de las lecciones de [`ii-windows`](https://github.com/TheCarlosS5/ii-windows). Su lenguaje visual toma inspiración de [illogical-impulse (ii)](https://github.com/end-4/dots-hyprland) y la personalización de Custom ROMs como crDroid, pero todo el motor, los servicios nativos de Windows y las superficies son 100% código propio escrito desde cero en C++20 bajo licencia MIT.

> [!WARNING]
> **Compatibilidad con StartAllBack:** Si usas **StartAllBack**, deshabilítalo o desinstálalo antes de usar LoomDesktop para evitar conflictos con la barra de tareas y el menú Inicio. Tanto el instalador como `Configuración → Sistema` detectan StartAllBack automáticamente y te avisan.

---

## ✨ Qué trae LoomDesktop

- **Barra superior editable y modular (`ii_bar`)** con reserva oficial AppBar:
  - **Modo edición interactivo** (desde `Configuración → Barra` o clic derecho en la barra): arrastra módulos horizontalmente para reordenarlos en vivo, haz clic derecho para ocultar o mostrar cualquier módulo y pulsa `Restablecer` o `Listo`.
  - **3 estilos visuales** (**Continua**, **Flotante** y **Píldoras / islas separadas**) + **transparencia ajustable (`0%–70%`)**.
  - **Módulo central configurable** (**Accesos rápidos** por defecto: Buscar, Fondos, Ajustes y Mostrar escritorio; o **Escritorios virtuales** animados), bandeja de sistema propia (con copia intacta en Explorer), ventana activa, métricas en vivo, multimedia, reloj y batería.
- **Efectos animados de ventanas acelerados por GPU (`WindowFX`) + rebote físico en el Dock**:
  - Animaciones nativas al **abrir**, **cerrar**, **minimizar hacia su icono exacto en el Dock**, **restaurar** y **ampliar/maximizar** ventanas con ocultación instantánea (`LWA_ALPHA = 0`) + handoff en 2 frames (sin aparición prematura, sin inyección de DLLs y con 0% CPU/VRAM en reposo).
  - **Rebote físico de iconos en el Dock**: al recogerse o abrirse una app, su icono en el Dock salta con resorte elástico y *squash-and-stretch* (asomando brevemente el Dock si está ocultable).
  - **4 estilos elegibles en `Configuración → Extras`**: **Android** (morph en squircle desde/hacia el icono real de la app estilo Pixel/HyperOS al abrir, cerrar y minimizar), **macOS** (Genie de 72 tiras con brillo de cristal líquido y zoom estilo Sequoia), **M3E Elástico** y **Hyprland** (pausados automáticamente en Modo Juego y pantalla completa).
- **Selector nativo `Alt + Tab` (`AltTabSwitcher`) + bloqueo limpio de `Win + Q` / `Win + S`**:
  - **Alt + Tab** recorre las ventanas por uso reciente. Mantén Alt y pulsa Tab o Shift+Tab para avanzar o retroceder entre páginas. Loom carga hasta diez miniaturas en vivo por página y activa la selección al soltar Alt.
  - **`Win + Q` y `Win + S`** abren directamente el Buscador/Spotlight de Loom en lugar de la búsqueda nativa de Windows.
- **Transparencia global de superficies (`0%–70%`)**:
  - Un solo ajuste en `Configuración → Estilo` (y `Barra`) aplica transparencia en vivo a **todo** el entorno: barra superior, Hub superior, Dock y sus menús/miniaturas, paneles laterales, widgets de escritorio, menú Inicio, buscador, selector `Alt + Tab`, píldora de esquina y ajustes — manteniendo siempre texto e iconos al 100% de nitidez.
- **Píldora flotante de esquina (`CornerPill`) + cambio de idioma `Win + Espacio`**:
  - Ubicada al ras de la esquina inferior derecha: muestra la distribución de teclado activa (`ESP`/`ENG`), cambia de idioma al hacer clic o con **`Win + Espacio`** mediante una píldora OSD animada de Loom (sin abrir el panel de Windows), botón **Mostrar escritorio** (`IShellDispatch4::ToggleDesktop`) y ocultación automática tanto en pantalla completa exclusiva como en **ventana sin bordes a pantalla completa**.
- **Preset visual completo `Material 3 Expressive` ↔ `macOS / iOS Liquid Glass` a 1 clic**:
  - Transforma **todo** el escritorio al instante desde `Configuración → Estilo`: barra de menú traslúcida con logo Apple y app activa en negrita (`Finder`), Dock en vidrio líquido con punto indicador circular macOS y zoom por muelles, **Spotlight** (`Alt + Space`) con selección azul macOS, **Centro de Control** (`Win + Alt + N`) con deslizadores blancos tipo iOS y medallones azules, **Ajustes del Sistema** con semáforos rojo/amarillo/verde e interruptores verdes iOS (`#34C759`), píldoras **Dynamic Island** en obsidiana y widgets de escritorio traslúcidos.
- **Perfiles `.loomprofile`**: exporta todo tu estilo (colores, barra, dock, relojes, widgets) a un archivo para guardarlo o compartirlo, e importa el de otros; nunca lleva tus carpetas, archivos ni opciones del sistema, y antes de importar Loom guarda tu estilo anterior.
- **Asistente de bienvenida y 4 estilos completos**: al instalar eliges entre **Material 3 Expressive**, **macOS / iOS Glass**, **Windows Glass** (dock arriba, barra con música abajo, todo en cristal) o **Minimalista**, más tema, colores y extras; cada elección se ve al instante y «Saltar» lo deja como estaba.
- **Reloj con profundidad estilo HyperOS**: lo cercano del fondo (montañas, árboles, personas) tapa parte del reloj gigante del escritorio. IA local opcional (Depth Anything V2, 27 MB, corre con WinML en tu PC) o detección del cielo sin descargas; colocación automática, 3 estilos, colores y números a elegir. Ver [docs/PERSONALIZACION.md](docs/PERSONALIZACION.md).
- **Atajos de Windows que abren Loom**: `Win`, `Win + Q/S`, `Win + A/N` (panel derecho), `Win + W` (tablero), `Win + C` (IA), `Win + R` (ejecutar), `Win + X` (menú de enlaces rápidos) y `Win + V` (portapapeles), todo restaurado al salir.
- **Pantalla de energía centrada tipo GNOME / M3E (`PowerOverlay`) + `Alt + F4` en el escritorio**:
  - Presiona **`Alt + F4`** en el escritorio (las apps normales siguen cerrándose igual) o pulsa el botón de apagado del Menú Inicio para abrir 5 botones táctiles centrados (**Bloquear · Suspender · Reiniciar · Apagar · Cerrar sesión**) con muelles de hover y atajos de teclado (`L · S · R · P · O · Esc`).
- **Hub superior M3E (`TopHub`)** desplegable al hacer clic en el reloj, la música o los recursos:
  - **Resumen:** perfil de Windows, reloj grande con segundos, calendario interactivo, telemetría rápida y **tarjeta personalizable para GIF transparente o imagen animada**.
  - **Música:** reproductor compacto dividido + **letras sincronizadas en vivo (LRCLIB)** con animaciones fluidas a 60/120 fps (píldora activa deslizante, escala/opacidad suave por línea y fundido superior/inferior) y ecualizador reactivo de respaldo.
  - **Rendimiento:** anillos radiales en vivo (CPU, RAM, Swap) y gráfico de área de 60 muestras.
- **Modo Juego (reducir animaciones)**:
  - Activable en `Configuración → Sistema` o como botón rápido en el panel derecho: desactiva la física de muelles, la nieve y las ondas para minimizar el uso de CPU/GPU al jugar.
- **Avisos de estado tipo OEM con retracción estilo iOS (`Osd`)**: píldoras dinámicas que emergen desde el borde de la barra superior y se recogen suavemente hacia arriba para **energía conectada / batería**, **ahorro de batería**, **Wi-Fi (con SSID)**, **Ethernet**, **Bluetooth**, **Bloq Mayús / Bloq Num / Bloq Despl** (vía Raw Input, 0% CPU en reposo), **silencio de audio / micrófono**, **modo juego** y **modo oscuro / claro**.
- **Notificaciones flotantes estilo Pixel + centro de notificaciones en vivo (`NotificationToasts` + `NotificationService`)**:
  - Lee en tiempo real el flujo nativo de notificaciones de Windows 11 (`wpndatabase.db` vía `winsqlite3.dll` + `FindFirstChangeNotificationW`, sin permisos de administrador, sin empaquetado MSIX y con **0% CPU/VRAM en reposo**).
  - Tarjetas flotantes aceleradas por GPU con **animaciones fluidas por muelles a 60/120 fps**, **deslizar 1:1 para descartar**, **pausa automática al pasar el ratón** con barra de cuenta regresiva suave, icono real de la app y **3 posiciones** (**Arriba derecha**, **Arriba centro estilo Pixel** y **Abajo derecha**) + botón **Probar notificación** en `Configuración → Extras`.
  - **100% conectadas a toda la personalización**: paleta dinámica HCT, modo oscuro/claro, preset **M3E** o **macOS Liquid Glass**, transparencia global (con suelo mínimo de legibilidad), fuente del entorno, escala UI, Modo Juego y ocultado automático en pantalla completa.
  - **Historial real de notificaciones** integrado en el panel derecho (`Win + Alt + N`) con botón `Limpiar`.
- **Dock inteligente con física de muelles, arrastre real y menú contextual nativo**: fijado (reservando espacio limpio con AppBar desde `Configuración → Dock`) o flotante, **clic izquierdo directo** para abrir/enfocar/minimizar apps, **reordenamiento persistente arrastrando iconos directamente** (fijados y abiertos), **menú contextual nativo M3E / macOS Glass** al hacer clic derecho con cierre inmediato al hacer clic izquierdo en el Dock, rebote físico de iconos al recogerse o abrirse apps, miniaturas DWM en vivo, auto-ajuste con muchas apps, zoom estilo macOS opcional e interacción con la nieve.
- **Personalización profunda estilo crDroid**:
  - **Colores dinámicos HCT** extraídos automáticamente del fondo de pantalla (`material-color-utilities`), 9 esquemas M3 y 3 niveles de contraste.
  - **21 fuentes abiertas integradas** (paquete crDroid & LMOSystemUIClock: Google Sans Flex, Poppins, Nunito, Rubik, Comfortaa, Exo 2, Quicksand, Plus Jakarta Sans, Space Grotesk, JetBrains Mono, Doto, Albert Sans, Audiowide, Cabin Sketch, Playfair Display, Special Elite, Syne…) seleccionables en vivo sin reiniciar.
  - **Widgets de escritorio** arrastrables con **sombreado personalizable (`Ninguno / Suave / Medio / Alto`)** y **rejilla de alineación con ajuste magnético de 24 DIP** activable/desactivable desde el editor: 10 estilos de reloj (*Nothing Dot Matrix*, *LMO Albert Split*, *Cyber*, *Sketch*, *Editorial Serif*, *Typewriter*…), música con letras sincronizadas, foto, recursos, clima, calendario, perfil y temporizador.
- **Carrusel de fondos de pantalla (`Ctrl + Win + Shift + W`)**: selector horizontal fluido con carpeta local configurable + botones aleatorios online (**Konachan** anime panorámico y **Aleatorio serio** vía Wallhaven HD).
- **Paneles laterales, buscador e Inicio propio**:
  - **Panel izquierdo (`Win + Alt + A`)** con **6 herramientas integradas y orden personalizable**: **IA (Gemini)**, **Imágenes**, **Notas rápidas persistentes**, **Calculadora científica con historial**, **Historial de portapapeles en vivo** y **Temporizador de enfoque** — reordenables desde el botón de ajuste en su barra superior.
  - **Panel derecho (`Win + Alt + N`)**: controles rápidos de Windows 11 y Pixel/Android editables (**Wi-Fi, Bluetooth, Luz nocturna en vivo, Ahorro de batería, Modo avión, Proyectar, Transmitir, Zona Wi-Fi, Compartir cerca, Accesibilidad, Modo juego**), mezclador por aplicación, brillo, calendario, tareas, sticker GIF propio y diseño responsivo sin solapamientos en anchos estrechos (`80%–90%`).
  - **Buscador (`Alt + Space`, `Win + Q`, `Win + S`)** con calculadora instantánea y **Menú Inicio propio** (con doble pulsación `Win` robusta y catálogo pre-calentado).
- **Identidad propia y convivencia segura con Windows**: logo minimalista embebido en `loom-shell.exe`, `loom-host.exe` e instalador. Si cierras Loom (`Ctrl + Alt + Shift + Q`), si ocurre un fallo o si desinstalas, la barra de tareas de Windows se restaura automáticamente.

---

## 📸 Capturas

<table>
  <tr>
    <td width="50%">
      <img src="web/public/media/macos-control-center.png" alt="Centro de Control estilo macOS / iOS Liquid Glass" />
      <p align="center"><b>macOS / iOS Liquid Glass</b> — Barra de menú Apple, Centro de Control con sliders blancos y Dock con punto macOS</p>
    </td>
    <td width="50%">
      <img src="web/public/media/macos-spotlight.png" alt="Buscador Spotlight estilo macOS" />
      <p align="center"><b>Spotlight (<code>Alt + Space</code>)</b> — Vidrio líquido, lupa limpia y selección azul macOS</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="web/public/media/macos-settings.png" alt="Ajustes del Sistema estilo macOS con semáforos e interruptores verdes iOS" />
      <p align="center"><b>Ajustes del Sistema macOS</b> — Semáforos nativos, barra editable e interruptores verdes iOS</p>
    </td>
    <td width="50%">
      <img src="web/public/media/power-overlay.png" alt="Pantalla de opciones de energía centrada tipo GNOME / M3E" />
      <p align="center"><b>Opciones de energía (<code>Alt + F4</code> en escritorio)</b> — 5 acciones centradas con atajos L·S·R·P·O</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="web/public/media/top-hub.png" alt="Hub superior M3E con GIF transparente personalizable" />
      <p align="center"><b>Hub superior M3E</b> — Reloj, calendario, telemetría, letras animadas y GIF transparente</p>
    </td>
    <td width="50%">
      <img src="web/public/media/macos-pills.png" alt="Barra superior en Píldoras traslúcidas editables" />
      <p align="center"><b>Barra en Píldoras editables</b> — Islas traslúcidas reordenables por arrastrar y soltar</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="web/public/media/wallpaper-carousel.png" alt="Carrusel de fondos de pantalla con Konachan y Wallhaven" />
      <p align="center"><b>Carrusel de fondos (<code>Ctrl+Win+Shift+W</code>)</b> — Carpeta local, Konachan y Wallhaven</p>
    </td>
    <td width="50%">
      <img src="web/public/media/desktop-osd.png" alt="Escritorio M3E y aviso de estado retráctil" />
      <p align="center"><b>Escritorio M3E y OSD estilo iOS</b> — Barra M3E, dock, widgets y píldoras retráctiles</p>
    </td>
  </tr>
</table>

---

## 🚀 Instalación rápida (Windows 11 x64)

### Opción 1 — Instalador recomendado (sin permisos de administrador)
1. Ve a [**Releases**](https://github.com/TheCarlosS5/LoomDesktop/releases/latest) y descarga el instalador de la última versión, **`LoomDesktop-Setup-X.Y.Z.exe`**.
2. Ejecútalo y sigue el asistente (en español o inglés):
   - Instala en `%LOCALAPPDATA%\LoomDesktop\app` sin pedir UAC.
   - Detecta automáticamente si **StartAllBack** está instalado y avisa para evitar conflictos.
   - Incluye las 21 fuentes integradas, icono propio embebido y binarios con CRT estático (**no requiere VC++ Redistributable**).
   - Permite activar el **inicio automático con Windows en prioridad alta** (`loom-host.exe --startup`).
   - Crea accesos directos en el Menú Inicio, incluyendo **Restaurar barra de tareas de Windows** y desinstalador limpio.

### Opción 2 — Versión portátil
1. Descarga **`LoomDesktop-Portable-X.Y.Z.zip`** desde [**Releases**](https://github.com/TheCarlosS5/LoomDesktop/releases/latest).
2. Descomprime en cualquier carpeta y ejecuta **`loom-host.exe`** (recomendado) o `loom-shell.exe`.

> [!NOTE]
> **Actualizaciones automáticas (desde la v1.7.0):** no hace falta volver a GitHub. Loom descarga cada versión nueva en segundo plano, la verifica con SHA-256 y se instala sola (al reiniciar Loom, tras 20 min sin usar el PC o con un clic en *Configuración → Actualizar*), conservando todos tus ajustes. Funciona tanto en la copia instalada como en la portátil. Si vienes de la v1.6.1 o anterior, instala la versión actual a mano una vez.

> [!TIP]
> **Garantía de recuperación:** Si por cualquier motivo quieres volver de inmediato a la barra de tareas estándar de Windows, pulsa `Ctrl + Alt + Shift + Q` (salida limpia), `Ctrl + Alt + Shift + R` (pánico del supervisor) o ejecuta `loom-shell.exe --restore-taskbar`.

---

## ⌨️ Atajos de teclado

| Atajo | Acción |
| :--- | :--- |
| `Alt + Space` · `Win + Q` · `Win + S` | Abrir buscador rápido / Spotlight de Loom (cubre la búsqueda de Windows) |
| `Alt + Tab` | Selector nativo de ventanas de Loom con miniaturas GPU en vivo |
| `Win + R` | Ejecutar un comando desde el buscador de Loom (cubre el cuadro Ejecutar) |
| `Win + X` | Menú de enlaces rápidos de Loom (cubre el de Windows) |
| `Win + V` | Historial del portapapeles de Loom: elige y se pega en tu app (cubre el de Windows) |
| `Ctrl + Win + Shift + W` | Abrir carrusel de fondos de pantalla (local / Konachan / Wallhaven) |
| `Win + Alt + A` | Abrir / cerrar panel izquierdo (IA + Imágenes) |
| `Win + Alt + N` | Abrir / cerrar panel derecho (ajustes rápidos, Wi-Fi, Bluetooth, tareas) |
| `Win + Alt + I` | Abrir configuración y personalización de LoomDesktop |
| `Ctrl + Win + Shift + D` | Alternar modo oscuro / claro al instante |
| `Alt + F4` (en escritorio) | Abrir pantalla centrada de opciones de energía (`PowerOverlay`) |
| `Clic derecho en barra` | Activar modo edición de la barra superior (arrastrar / ocultar módulos) |
| `Clic en reloj / música / CPU` | Abrir Hub superior M3E (`Resumen`, `Música`, `Rendimiento`) |
| `Ctrl + Alt + Shift + Q` | Salir limpiamente y restaurar la barra de tareas de Windows |
| `Ctrl + Alt + Shift + R` | Cierre de emergencia desde `loom-host.exe` |

---

## ⚡ Arquitectura y rendimiento

| Métrica | Objetivo / Comportamiento real |
| :--- | :--- |
| **CPU en reposo** | **0.0%** — bucle de mensajes pasivo (`GetMessageW` / `MsgWaitForMultipleObjects`), se despierta solo ante eventos del sistema o muelles activos |
| **Memoria RAM** | **~30–55 MB** residente en reposo |
| **VRAM** | **< 30 MB** — las superficies GPU y bitmaps de paneles cerrados se liberan automáticamente |
| **Arranque en frío** | **< 400 ms** — binario nativo C++20 con CRT estático, cero runtimes JS/QML |
| **Animaciones** | Muelles armónicos amortiguados M3E (`Spatial` & `Effects`) 100% interrumpibles sobre DirectComposition |

```text
LoomDesktop/
├── apps/
│   ├── host/           # loom-host.exe — supervisor Job Object, espera a Explorer, prioridad alta y pánico
│   └── shell/          # loom-shell.exe — barra M3E, TopHub, OSD, dock, carrusel, paneles y widgets
├── libs/
│   ├── core/           # logging estructurado, minidumps, JSON, calculadora y StateMailbox
│   ├── sys/            # servicios nativos Win32/WinRT (AppBar, TrayHost, Core Audio, WLAN, BT, energía)
│   └── m3e/            # DirectComposition, Direct2D 1.3, DirectWrite, muelles M3E y paletas HCT
├── tools/
│   ├── dev/            # setup-toolchain.ps1 y fetch-deps.ps1 (dependencias fijadas con SHA-256)
│   └── installer/      # LoomDesktop.iss (Inno Setup 6) y build-release.ps1
├── tests/              # pruebas CTest (muelles, paleta, calculadora, ajustes, actualizador, Alt+Tab, profundidad…)
├── web/                # sitio de presentación (Vite + React) y capturas en web/public/media
└── docs/               # GUIA.md, BITACORA.md, ARCHITECTURE.md, bóveda Obsidian (docs/vault) y el anuncio
```

---

## 🛠️ Compilar desde el código fuente

1. **Instalar la cadena C++20** (Visual Studio 2022 Build Tools, LLVM/`clang-cl`, CMake, Ninja):
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\dev\setup-toolchain.ps1
   ```
2. **Descargar dependencias fijadas por SHA-256** (`material-color-utilities`, `yoga` y las 21 fuentes OFL/Apache):
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\dev\fetch-deps.ps1
   ```
3. **Configurar, compilar y probar:**
   ```powershell
   cmake --preset clang-release
   cmake --build --preset clang-release
   ctest --preset clang-release --output-on-failure
   ```
4. **Generar instalador y paquete portátil** (requiere Inno Setup 6: `winget install JRSoftware.InnoSetup`):
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\installer\build-release.ps1
   ```
   La versión sale de `project(LoomDesktop VERSION …)` en `CMakeLists.txt` (y debe coincidir con `AppVersion` de `tools/installer/LoomDesktop.iss`). Publica siempre los tres archivos `LoomDesktop-Setup-X.Y.Z.exe`, `LoomDesktop-Portable-X.Y.Z.zip` y `SHA256SUMS.txt` con esos nombres: el actualizador automático los busca así y no instala nada sin suma SHA-256.

---

## 📚 Documentación

- [Guía de usuario (`docs/GUIA.md`)](docs/GUIA.md) — atajos, paneles, prefijos del buscador y personalización.
- [Arquitectura (`docs/ARCHITECTURE.md`)](docs/ARCHITECTURE.md) — motor gráfico, servicios y hoja de ruta.
- [Registro de cambios (`CHANGELOG.md`)](CHANGELOG.md) — novedades por versión.
- [Bóveda de Obsidian (`docs/vault/`)](docs/vault/00%20Inicio.md) — mapa técnico módulo por módulo.

---

## 📄 Licencia y atribuciones

- Código fuente de **LoomDesktop**: [Licencia MIT](LICENSE).
- Dependencias open-source: [Google Material Color Utilities](https://github.com/material-foundation/material-color-utilities) (Apache-2.0), [Meta Yoga](https://github.com/facebook/yoga) (MIT), fuentes de Google Fonts / crDroid / LMOSystemUIClock (SIL OFL / Apache-2.0), Material Symbols Rounded (Apache-2.0) y logotipos opcionales de Simple Icons (CC0).
