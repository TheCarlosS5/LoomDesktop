# Changelog

Todos los cambios relevantes de **LoomDesktop** se documentan en este archivo.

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
