---
tipo: modulo
capa: shell
fuente: [apps/shell/src/settings.h, apps/shell/src/settings.cpp]
aliases: [LoomSettings, settings.json]
tags: [loom/shell]
---

# settings

`LoomSettings`: la personalización de Loom en `settings.json`. Cada campo tiene un valor por defecto,
así que un archivo viejo o incompleto sigue cargando.

**Grupos de campos:**
- **Estilo:** `dark`, `wallpaper_color`, `accent`, `variant` ([[palette]]), `contrast`, `ui_scale`
  ([[Escalado de la interfaz]]), `left_panel`/`right_panel`, `season`
  (`none` por defecto, `auto` o `christmas`; ver `Christmas()`) y `snow`.
- **Barra:** `clock_24h`, `screen_corners`, `utility_buttons`, `tray_enabled`, `tray_monochrome` y
  `edge_sliders`.
- **Dock:** `dock_enabled`, `dock_monochrome`, `dock_pinned`, `dock_start_left`, `dock_size`,
  `dock_magnify` y `dock_icon`.
- **Extras:** `sticker`, `notify_sound*` ([[tones]]) y `lyrics` ([[lyrics]]).
- **Sistema:** ocultar la barra de tareas, Inicio propio y Alt+Espacio.
- **Efectos de ventanas** ([[window_fx]]):
  - `fx_open_close`, `fx_minimize`, `fx_maximize`: JSON `fxOpenClose`/`fxMinimize`/`fxMaximize`,
    activados por defecto;
  - `fx_exclude`: JSON `fxExclude`, lista de `.exe` separados por comas.
- **Actualizaciones** ([[update_manager]]):
  - `update_auto`: `updateAuto`, activado;
  - `update_auto_install`: `updateAutoInstall`, activado;
  - `update_beta`: `updateBeta`, desactivado;
  - `update_skip`: `updateSkip`, versión omitida.

**Quién la usa:**
- Se carga en [[shell-main]].
- Se edita en [[settings_window]]: cada cambio se guarda y se aplica en vivo.

ParseSettings y SerializeSettings se prueban en memoria, incluidos los ocho campos de efectos y actualizaciones.
- **`winShellKeys`** (v1.8.0, por defecto `true`): `Win+A`/`Win+N`/`Win+W`/`Win+C` abren los paneles
  de Loom, y desde v1.9.0 también `Win+R`/`Win+X` (solo con `replaceStart`).
- **`clockParallax`** (v1.9.0, `true`): paralaje de los relojes con profundidad ([[widgets]]).
- **`dockIconShape`** (v1.9.0, 0): forma de los iconos del [[dock]]: 0 original, 1 círculo,
  2 squircle, 3 cuadrado redondeado.
- **`layout`** (v1.8.0, `"classic"`): `"flipped"` es Windows Glass ([[shell_layout]]).
- **`setupDone`** (v1.8.0): el [[welcome_wizard]] ya corrió. Si falta en un archivo existente, vale
  `true`.
- **`clockTone`** y **`clockFont`** (v1.8.0, 0 y 0): colores de los relojes HyperOS (dos tonos,
  blanco, acento) y sus números.
  - `clockFont` va de 0 a `kClockFontCount - 1` (9 desde v1.9.0): condensados, finos, redondos,
    Google Sans, Doto, Playfair, Audiowide, Syne y Space Grotesk.
- **`clockDepth`** y **`depthCover`** (v1.8.0, `true` y 30): reloj con profundidad de [[widgets]]
  (estilo HyperOS) y cuánto del reloj puede tapar el paisaje (0–80 %; la configuración ofrece 15/30/50).