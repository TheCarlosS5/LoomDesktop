<div align="center">

![LoomDesktop — Material 3 Expressive Shell for Windows 11](docs/media/banner.jpg)

# LoomDesktop

**Entorno de escritorio nativo Material 3 Expressive (M3E) para Windows 11**  
Escrito desde cero en **C++20 · Direct2D 1.3 · DirectWrite · DirectComposition** — sin Electron, sin QML, sin WebView y sin dependencias externas.

[![Release](https://img.shields.io/github/v/release/TheCarlosS5/LoomDesktop?style=for-the-badge&color=8EA8FF&label=Release)](https://github.com/TheCarlosS5/LoomDesktop/releases/latest)
[![Platform](https://img.shields.io/badge/Windows%2011-x64-6750A4?style=for-the-badge&logo=windows11&logoColor=white)](https://github.com/TheCarlosS5/LoomDesktop/releases/latest)
[![C++20](https://img.shields.io/badge/C%2B%2B20-Native%20DComp-5B7CFA?style=for-the-badge&logo=cplusplus&logoColor=white)](#arquitectura-y-rendimiento)
[![License: MIT](https://img.shields.io/badge/License-MIT-B4C5FF?style=for-the-badge)](LICENSE)

[Descargar Instalador (v1.0.0)](https://github.com/TheCarlosS5/LoomDesktop/releases/latest) · [Galería](#-capturas) · [Atajos](#-atajos-de-teclado) · [Compilar](#-compilar-desde-el-código-fuente) · [Guía de uso](docs/GUIA.md)

</div>

---

> [!NOTE]
> **LoomDesktop** evoluciona a partir de las lecciones de [`ii-windows`](https://github.com/TheCarlosS5/ii-windows). Su lenguaje visual toma inspiración de [illogical-impulse (ii)](https://github.com/end-4/dots-hyprland) y la personalización de Custom ROMs como crDroid, pero todo el motor, los servicios nativos de Windows y las superficies son 100% código propio escrito desde cero en C++20 bajo licencia MIT.

---

## ✨ Qué trae LoomDesktop

- **Barra superior Material 3 Expressive (`ii_bar`)** con reserva oficial AppBar, esquinas redondeadas de pantalla, espacios de trabajo virtuales animados con muelles, bandeja de sistema propia (con copia intacta en Explorer), ventana activa, métricas en vivo, multimedia, reloj y batería.
- **Hub superior M3E (`TopHub`)** desplegable al hacer clic en el reloj, la música o los recursos:
  - **Resumen:** perfil de Windows, reloj grande con segundos, calendario interactivo, telemetría rápida y **tarjeta personalizable para GIF transparente o imagen animada**.
  - **Música:** reproductor único con fondo difuminado de carátula y barra de progreso ondulada M3E.
  - **Rendimiento:** anillos radiales en vivo (CPU, RAM, Swap) y gráfico de área de 60 muestras.
- **Avisos de estado tipo OEM con retracción estilo iOS (`Osd`)**: píldoras dinámicas que emergen desde el borde de la barra superior y se recogen suavemente hacia arriba para **energía conectada / batería**, **ahorro de batería**, **Wi-Fi (con SSID)**, **Ethernet**, **Bluetooth**, **Bloq Mayús / Bloq Num / Bloq Despl** (vía Raw Input, 0% CPU en reposo), **silencio de audio / micrófono** y **modo oscuro / claro**.
- **Dock inteligente con física de muelles**: fijado (reservando espacio limpio con AppBar) o flotante, miniaturas DWM en vivo, auto-ajuste cuando hay muchas apps para no desbordar nunca la pantalla y soporte para tema navideño opcional.
- **Personalización profunda estilo crDroid**:
  - **Colores dinámicos HCT** extraídos automáticamente del fondo de pantalla (`material-color-utilities`), 9 esquemas M3 y 3 niveles de contraste.
  - **21 fuentes abiertas integradas** (paquete crDroid & LMOSystemUIClock: Google Sans Flex, Poppins, Nunito, Rubik, Comfortaa, Exo 2, Quicksand, Plus Jakarta Sans, Space Grotesk, JetBrains Mono, Doto, Albert Sans, Audiowide, Cabin Sketch, Playfair Display, Special Elite, Syne…) seleccionables en vivo sin reiniciar.
  - **Widgets de escritorio** arrastrables: 10 estilos de reloj (incluyendo *Nothing Dot Matrix*, *LMO Albert Split*, *Cyber*, *Sketch*, *Editorial Serif*, *Typewriter*), música con letras sincronizadas, foto, recursos, clima, calendario, perfil y temporizador.
- **Carrusel de fondos de pantalla (`Ctrl + Win + Shift + W`)**: selector horizontal fluido con carpeta local configurable + botones aleatorios online (**Konachan** anime panorámico y **Aleatorio serio** vía Wallhaven HD).
- **Paneles laterales, buscador e Inicio propio**:
  - **Panel izquierdo (`Win + Alt + A`)**: asistente IA (Gemini) + explorador de **Imágenes**.
  - **Panel derecho (`Win + Alt + N`)**: controles rápidos tipo Pixel/Android editables, Wi-Fi y Bluetooth integrados, mezclador por aplicación, brillo, calendario, tareas y sticker animado.
  - **Buscador (`Alt + Space`)** con calculadora instantánea y **Menú Inicio propio** (opcional).
- **Convive con Windows con seguridad total**: si cierras Loom (`Ctrl + Alt + Shift + Q`), si ocurre un fallo o si desinstalas, la barra de tareas de Windows se restaura automáticamente. También incluye acceso directo de recuperación `Restaurar barra de tareas de Windows` (`loom-shell.exe --restore-taskbar`).

---

## 📸 Capturas

<table>
  <tr>
    <td width="50%">
      <img src="docs/media/top-hub.png" alt="Hub superior M3E con GIF transparente personalizable" />
      <p align="center"><b>Hub superior M3E</b> — Reloj, calendario, telemetría y GIF transparente personalizable</p>
    </td>
    <td width="50%">
      <img src="docs/media/desktop-osd.png" alt="Escritorio M3E y aviso de estado retráctil" />
      <p align="center"><b>Escritorio y OSD estilo iOS</b> — Barra M3E, dock, widgets y píldoras retráctiles</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/media/wallpaper-carousel.png" alt="Carrusel de fondos de pantalla con Konachan y Wallhaven" />
      <p align="center"><b>Carrusel de fondos (<code>Ctrl+Win+Shift+W</code>)</b> — Carpeta local, Konachan y Wallhaven</p>
    </td>
    <td width="50%">
      <img src="docs/media/settings.png" alt="Panel de configuración con colores dinámicos y fuentes crDroid" />
      <p align="center"><b>Personalización en vivo</b> — Paletas M3 dinámicas y cuadrícula de fuentes crDroid</p>
    </td>
  </tr>
</table>

---

## 🚀 Instalación rápida (Windows 11 x64)

### Opción 1 — Instalador recomendado (sin permisos de administrador)
1. Ve a [**Releases**](https://github.com/TheCarlosS5/LoomDesktop/releases/latest) y descarga **`LoomDesktop-Setup-1.0.0.exe`**.
2. Ejecútalo y sigue el asistente (en español o inglés):
   - Instala en `%LOCALAPPDATA%\LoomDesktop\app` sin pedir UAC.
   - Incluye las 21 fuentes integradas y binarios con CRT estático (**no requiere VC++ Redistributable**).
   - Permite activar el **inicio automático con Windows en prioridad alta** (`loom-host.exe --startup`).
   - Crea accesos directos en el Menú Inicio, incluyendo **Restaurar barra de tareas de Windows** y desinstalador limpio.

### Opción 2 — Versión portátil
1. Descarga **`LoomDesktop-Portable-1.0.0.zip`** desde [**Releases**](https://github.com/TheCarlosS5/LoomDesktop/releases/latest).
2. Descomprime en cualquier carpeta y ejecuta **`loom-host.exe`** (recomendado) o `loom-shell.exe`.

> [!TIP]
> **Garantía de recuperación:** Si por cualquier motivo quieres volver de inmediato a la barra de tareas estándar de Windows, pulsa `Ctrl + Alt + Shift + Q` (salida limpia), `Ctrl + Alt + Shift + R` (pánico del supervisor) o ejecuta `loom-shell.exe --restore-taskbar`.

---

## ⌨️ Atajos de teclado

| Atajo | Acción |
| :--- | :--- |
| `Alt + Space` | Abrir buscador rápido y calculadora |
| `Ctrl + Win + Shift + W` | Abrir carrusel de fondos de pantalla (local / Konachan / Wallhaven) |
| `Win + Alt + A` | Abrir / cerrar panel izquierdo (IA + Imágenes) |
| `Win + Alt + N` | Abrir / cerrar panel derecho (ajustes rápidos, Wi-Fi, Bluetooth, tareas) |
| `Win + Alt + I` | Abrir configuración y personalización de LoomDesktop |
| `Ctrl + Win + Shift + D` | Alternar modo oscuro / claro al instante |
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
├── tests/              # pruebas unitarias CTest (muelles, paleta M3E, calculadora)
└── docs/               # GUIA.md, BITACORA.md, ARCHITECTURE.md y bóveda Obsidian (docs/vault)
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
   powershell -ExecutionPolicy Bypass -File tools\installer\build-release.ps1 -Version 1.0.0
   ```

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
