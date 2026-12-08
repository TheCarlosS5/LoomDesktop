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
  - [[dock]]: dock con ampliación, miniaturas y botón de inicio ([[start_icons]]).
  - [[start_menu]]: Inicio propio.
  - [[launcher]]: buscador (Alt+Espacio).
- **Paneles:**
  - [[sidebar_left]]: IA ([[gemini]]) e imágenes ([[booru]]).
  - [[sidebar_right]]: ajustes rápidos ([[sidebar_right_quick]]), calendario y tareas.
- **Escritorio:**
  - [[widgets]]: widgets del escritorio (+ [[lyrics]]).
  - [[snow]]: nieve; decoraciones de [[seasonal]].
- **Herramientas:**
  - [[settings_window]]: ajustes de Loom.
  - [[color_picker]]: cuentagotas.

## Soporte
- [[settings]]: `LoomSettings` y `settings.json`.
- [[hotkeys]]: atajos globales.
- [[shell_layout]]: banda del dock compartida con los paneles.
- [[stickers]], [[tones]], [[strings]].

Depende de [[loom_m3e]], [[loom_sys]] y [[loom_core]].
