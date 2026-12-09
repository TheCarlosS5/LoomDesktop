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

Motor nativo de efectos animados de ventanas acelerados por GPU (**Direct2D 1.3 + DirectComposition**) para transiciones de **abrir**, **minimizar**, **restaurar** y **maximizar / ampliar** ventanas sin inyección de DLLs.

## Arquitectura

- Superficie `DCompWindow` a pantalla completa (`click_through = true`, `topmost = true`, `no_activate = true`) que permanece oculta con su superficie GPU liberada cuando `anims_` está vacío (**0% CPU y 0 MB VRAM en reposo**).
- Escucha eventos fuera de contexto (`SetWinEventHook` con `WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS`): `EVENT_OBJECT_SHOW`, `EVENT_SYSTEM_MINIMIZESTART`, `EVENT_SYSTEM_MINIMIZEEND`, `EVENT_OBJECT_LOCATIONCHANGE` y `EVENT_OBJECT_DESTROY`.
- Captura la textura real de la ventana vía `PrintWindow(hwnd, dc, PW_RENDERFULLCONTENT)` (escalada a ≤1080 px) tras ocultar visualmente la ventana con `LWA_ALPHA = 0` (`CloakWindow`), y realiza un **handoff en 2 frames** (`UncloakWindow` detrás del último frame opaco) para evitar que la ventana real aparezca antes de terminar la animación. Incluye temporizador de seguridad (`650 ms`) y `UncloakAll()` garantizado al salir o pausar.
- Consulta `Dock::IconScreenRectFor(hwnd)` en `[[dock]]` para dirigir los efectos de minimizar y restaurar al icono exacto de esa aplicación.
- Desactiva temporalmente `SPI_SETANIMATION.iMinAnimate` mientras está activo y siempre restaura el valor original al desactivarse, entrar en Modo Juego, pantalla completa o salir.

## Estilos (`settings.window_fx`)

- `genie`: **Lámpara Mágica (macOS Genie)** — 64 tiras horizontales curvadas por una sigmoide cúbica hacia/desde el icono del Dock + pulso luminoso.
- `m3e`: **M3E Elástico** — muelles con overshoot suave y halo del color dinámico.
- `hypr`: **Hyprland** — pop-in ágil con deslizamiento vertical y borde acentuado.
- `fade`: **Suave** — escala y desvanecimiento rápidos.
- `none`: desactivado.
