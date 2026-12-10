---
tipo: modulo
capa: loom-shell
fuente:
  - apps/shell/src/window_fx.h
  - apps/shell/src/window_fx.cpp
aliases:
  - WindowFX
  - Efectos de ventanas
tags:
  - shell
  - dcomp
  - animations
  - genie
---

# `window_fx` (`WindowFX`)

Motor nativo de efectos animados de ventanas acelerados por GPU (**Direct2D 1.3 + DirectComposition**) para transiciones de **abrir**, **cerrar**, **minimizar**, **restaurar** y **maximizar / ampliar** ventanas sin inyección de DLLs.

## Arquitectura

- Superficie `DCompWindow` a pantalla completa de altura `monitor_h - 1` (`click_through = true`, `topmost = true`, `no_activate = true`, evitando falsos positivos `ABN_FULLSCREENAPP`) que permanece oculta con su superficie GPU liberada cuando `anims_` está vacío (**0% CPU y 0 MB VRAM en reposo**).
- Escucha eventos fuera de contexto (`SetWinEventHook` con `WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS`): `EVENT_OBJECT_SHOW`, `EVENT_SYSTEM_MINIMIZESTART`, `EVENT_SYSTEM_MINIMIZEEND`, `EVENT_OBJECT_LOCATIONCHANGE`, `EVENT_OBJECT_HIDE` y `EVENT_OBJECT_DESTROY`.
- Mantiene una caché LRU ligera (máx. 10 ventanas, ≤540 px) actualizada en cambios de foco para poder animar también el **cierre** de apps (`AnimKind::Close`) hacia su icono del Dock.
- Captura la textura real de la ventana vía `PrintWindow(hwnd, dc, PW_RENDERFULLCONTENT)` (escalada a ≤1080 px) tras ocultar visualmente la ventana con `LWA_ALPHA = 0` (`CloakWindow`), y realiza un **handoff en 2 frames** (`UncloakWindow` detrás del último frame opaco) para evitar que la ventana real aparezca antes de terminar la animación. Incluye temporizador de seguridad (`650 ms`) y `UncloakAll()` garantizado al salir o pausar.
- Se conecta con `[[dock]]` mediante tres callbacks: `dock_icon_rect` (`Dock::IconScreenRectFor`), `dock_icon_pixels` (`Dock::IconPixelsFor`, icono real para el morph Android) y `on_dock_bounce` (`Dock::BounceIconFor`, salto físico con resorte y asomado breve en auto-ocultar).
- Desactiva temporalmente `SPI_SETANIMATION.iMinAnimate` mientras está activo y siempre restaura el valor original al desactivarse, entrar en Modo Juego, pantalla completa o salir.

## Robustez y filtros (v1.7.0)

- **Filtros:**
  - `SetFilters(open_close, minimize, maximize, exclude)`: interruptores de Configuración → Extras;
  - `fxExclude`: lista de `.exe` que nunca se animan (cacheada en `TrackedWin::excluded`).
- **Apps colgadas:** `Responsive(hwnd)` (`IsHungAppWindow` + `SendMessageTimeout(WM_NULL, 80 ms)`). Una
  ventana que no responde no se oculta ni se captura, porque `PrintWindow` sobre ella bloqueaba el hilo
  de la interfaz (issue #24).
- **Consolas:** `ConsoleWindowClass` y `PseudoConsoleWindow` nunca se ocultan.
- **Captura sin desplazamiento:** `PrintWindow` pinta el rectángulo de `GetWindowRect`, que incluye los
  bordes invisibles. Se captura entero y se recorta desde el desplazamiento hasta
  `DWMWA_EXTENDED_FRAME_BOUNDS`. Antes, la animación acababa 7 px a la izquierda (issue #30).
- **A prueba de caídas:** cada vez que se oculta o se muestra una ventana se llama a `SaveGuard()`
  ([[window_utils]]).

## Estilos (`settings.window_fx`)

- `android`: **Android (por defecto en M3E)** — arco parabólico con morph continuo ventana ↔ squircle con el icono real de la app hacia/desde su posición en el Dock (al abrir, cerrar, minimizar y restaurar), onda M3E y salto físico del icono.
- `macos` (compat. `"genie"`): **macOS** — Quartz Genie de 72 tiras horizontales seno-cúbicas con brillo especular de cristal líquido + apertura/zoom cristal estilo Sequoia y salto físico en el Dock.
- `m3e`: **M3E Elástico** — muelles con overshoot suave y halo del color dinámico.
- `hypr` (compat. `"fade"`): **Hyprland** — pop-in ágil con deslizamiento vertical y borde acentuado.
- `none`: desactivado.
