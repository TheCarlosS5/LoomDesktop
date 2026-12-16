---
tipo: indice
capa: shell
tags: [loom/shell]
---

# loom-shell.exe

El proceso visible de Loom, en `apps/shell/src/`. [[shell-main]] lo arma y conecta todo.

## Superficies (cada una es una ventana `DCompWindow`)
- **Barra:**
  - [[ii_bar]]: barra superior, esquinas de pantalla y dueña de los servicios.
  - [[tray_popup]]: iconos de la bandeja, desplegable y tooltips.
  - [[osd]]: indicador de volumen y brillo.
  - [[edge_sliders]]: deslizadores de los bordes.
- **Dock e Inicio:**
  - [[dock]]: dock con ampliación opcional, interacción con nieve, miniaturas y botón de inicio ([[start_icons]]).
  - [[corner_pill]]: píldora flotante inferior derecha con idioma/teclado y Mostrar escritorio.
  - [[start_menu]]: Inicio propio.
  - [[power_overlay]]: pantalla centrada de opciones de energía (botón de apagado y `Alt+F4` en escritorio).
  - [[quick_link_menu]]: menú de enlaces rápidos de Loom (`Win+X`).
  - [[profiles]]: perfiles `.loomprofile` (exportar e importar la apariencia).
  - [[alt_tab]]: selector nativo `Alt+Tab` con miniaturas GPU DWM en vivo.
  - [[launcher]]: buscador (`Alt+Espacio`, `Win+Q`, `Win+S`).
- **Paneles:**
  - [[top_hub]]: hub superior centrado M3E (Resumen, Música, Rendimiento) al hacer clic en reloj, fecha, música o recursos.
  - [[sidebar_left]]: IA ([[gemini]]) e imágenes ([[booru]]).
  - [[sidebar_right]]: ajustes rápidos ([[sidebar_right_quick]]), calendario y tareas.
- **Escritorio:**
  - [[widgets]]: widgets del escritorio (+ [[lyrics]]).
  - [[wallpaper_carousel]]: carrusel horizontal de fondos de pantalla (`Ctrl+Win+Shift+W`).
  - [[window_fx]]: efectos animados GPU de ventanas al abrir, minimizar, restaurar y ampliar (Lámpara Mágica, M3E, Hyprland, Suave).
  - [[snow]]: nieve; decoraciones de [[seasonal]].
- **Herramientas:**
  - [[settings_window]]: ajustes de Loom.
  - [[update_manager]]: actualizaciones automáticas (con [[updater]] y [[loom-host]]).
  - [[color_picker]]: cuentagotas.

## Soporte
- [[settings]]: `LoomSettings` y `settings.json`.
- [[hotkeys]]: atajos globales.
- [[shell_layout]]: banda del dock compartida con los paneles.
- [[stickers]], [[tones]], [[strings]].

Depende de [[loom_m3e]], [[loom_sys]] y [[loom_core]].
