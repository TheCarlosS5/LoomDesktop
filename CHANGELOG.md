# Changelog

Todos los cambios relevantes de **LoomDesktop** se documentan en este archivo.

## [1.1.0] — 2026-12-08

Actualización mayor de personalización, animaciones fluidas, identidad visual y pruebas de estrés.

### Novedades principales
- **Barra superior editable y modular (`IiBar`)**:
  - **Modo edición interactivo** (desde `Configuración → Barra` o clic derecho en la barra): arrastra los módulos horizontalmente para reordenarlos en vivo, haz clic derecho en un módulo para ocultarlo o mostrarlo, y guarda o restablece al instante.
  - **3 estilos visuales**: **Continua**, **Flotante** (píldora completa) y **Píldoras** (islas separadas por módulo).
  - **Transparencia configurable** (`0%`, `15%`, `30%`, `50%`, `70%`).
- **Pantalla de energía centrada tipo GNOME / M3E (`PowerOverlay`) + `Alt + F4` en el escritorio**:
  - Intercepta `Alt + F4` exclusivamente cuando el escritorio de Windows está enfocado (las ventanas de apps siguen cerrándose normalmente) y reemplaza el menú pequeño de apagado en el Menú Inicio.
  - 5 botones grandes centrados (**Bloquear · Suspender · Reiniciar · Apagar · Cerrar sesión**) con muelles por tarjeta y atajos de teclado (`L · S · R · P · O`, flechas + `Enter`, `Esc`).
- **Preset visual `macOS / iOS Glass` a 1 clic**:
  - Interruptor rápido en `Configuración → Estilo` entre **Material 3 Expressive** y **macOS / iOS Glass** (barra y dock traslúcidos con borde especular, zoom de iconos estilo macOS, resortes suaves tipo Apple y píldoras **Dynamic Island** en obsidiana).
- **Letras sincronizadas fluidas en `TopHub` (pestaña `Música`)**:
  - Reproductor compacto dividido + panel de letras LRCLIB con animaciones continuas a 60/120 fps: píldora activa deslizante con muelles, interpolación suave de tamaño/opacidad/desplazamiento por línea y fundido degradado en los bordes superior e inferior.
- **Modo Juego (reducir animaciones)**:
  - Disponible en `Configuración → Sistema` y como botón rápido (`Modo juego`) en el panel derecho, con notificación OSD. Reduce muelles globales (`SetReducedMotion`) y pausa nieve, ondas y ecualizadores para liberar CPU/GPU al jugar.
- **Identidad visual y logo minimalista propio**:
  - Nuevo icono minimalista embebido como recurso Win32 (`loom.ico`, 16–256 px) en `loom-shell.exe`, `loom-host.exe`, Menú Inicio, Administrador de tareas e instalador `LoomDesktop-Setup-1.1.0.exe`.
- **Compatibilidad con StartAllBack**:
  - Detección automática de StartAllBack en el instalador Inno Setup y en `Configuración → Sistema` recomendando deshabilitarlo o desinstalarlo para evitar conflictos con la barra y el Menú Inicio.
- **Mejoras de pruebas de estrés**:
  - Doble pulsación rápida de la tecla `Win` corregida (hilo emisor FIFO dedicado + disparador `0x97` sin modificadores + `IsRestorableFocusTarget` en `DCompWindow`), evitando aperturas accidentales del Inicio/Buscar de Windows.
  - La nieve ahora aterriza, se acumula y se sacude sobre la píldora del Dock (`Dock::PillScreenRect`) sin convertir el Dock en ventana de aplicación.
  - El zoom de iconos del Dock viene desactivado por defecto (`dock_magnify = false`, activable en Dock o con el preset macOS/iOS).

## [1.0.0] — 2026-12-08

Primera release pública con instalador nativo para Windows 11 x64 y paquete portátil.

### Novedades principales
- **Instalador nativo de Windows 11 (`LoomDesktop-Setup-1.0.0.exe`)** hecho con Inno Setup 6:
  - Instalación por usuario sin UAC en `%LOCALAPPDATA%\LoomDesktop\app`.
  - Inicio automático opcional en **prioridad alta** (`loom-host.exe --startup`) con espera segura a `explorer.exe`.
  - Cierre ordenado (`--quit`) en actualizaciones y restauración automática de la barra de tareas al desinstalar.
  - CRT estático sin dependencias externas (no requiere VC++ Redistributable).
- **Hub superior M3E (`TopHub`)**:
  - Desplegable centrado bajo la barra al pulsar el reloj, fecha, música o recursos (`Resumen`, `Música`, `Rendimiento`).
  - Reproductor de música consolidado en una sola pestaña (`Música`) con barra ondulada M3E.
  - Tarjeta de **GIF transparente / imagen animada personalizable** en `Resumen` (`hub-art.gif` con respaldo a `sticker.gif`).
- **Avisos de estado tipo OEM con retracción estilo iOS (`Osd`)**:
  - Píldoras M3E que emergen desde la barra superior y se recogen suavemente hacia arriba.
  - Eventos de cargador / batería, ahorro de batería, Wi-Fi (encendido/apagado + SSID), Ethernet, Bluetooth, Bloq Mayús / Bloq Num / Bloq Despl (vía Raw Input, 0% CPU en reposo), silencio de sonido / micrófono y modo oscuro / claro.
- **Carrusel de fondos de pantalla (`Ctrl + Win + Shift + W`)**:
  - Navegación horizontal fluida con carpeta local configurable.
  - Botones online integrados: **Konachan** (anime panorámico) y **Aleatorio serio** (Wallhaven HD).
- **Personalización tipo crDroid**:
  - 21 fuentes abiertas integradas con selector visual en vivo en `Configuración de Loom`.
  - 10 estilos de reloj en los widgets de escritorio (incluyendo *Nothing Dot Matrix*, *LMO Albert Split*, *Cyber*, *Sketch*, *Editorial Serif* y *Typewriter*).
- **Fiabilidad del Dock y paneles en cualquier PC**:
  - Solucionado el conflicto de reserva AppBar del dock fijado con `TrayHost` (`TrayHost::ScopedYield` + reenvío síncrono `WM_COPYDATA` + re-registro al reiniciar Explorer).
  - Auto-escalado del dock con muchas aplicaciones y sincronización con paneles laterales (`SetWindowRgn` + `on_layout_changed`).
  - Pestaña de galería renombrada a **Imágenes** y modo navideño del dock simplificado a gorritos.
