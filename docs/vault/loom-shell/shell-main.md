---
tipo: modulo
capa: shell
fuente: [apps/shell/src/main.cpp]
aliases: [main.cpp del shell, wWinMain]
tags: [loom/shell]
---

# shell-main (`apps/shell/src/main.cpp`)

Punto de entrada de `loom-shell.exe`. **Toda la conexión entre módulos está aquí.**

## Arranque, en orden
1. Registro ([[log]]), cierre por fallo ([[crash]]), mutex de instancia única y argumentos
   (`--keep-taskbar`, `--restore-taskbar`, `--open-settings`).
2. `LoadSettings` ([[settings]]), `m3e::SetUiScale` ([[Escalado de la interfaz]]) y fuentes desde
   `assets\fonts` ([[type_engine]]).
3. Ocultar la barra de tareas ([[taskbar]]) y el Inicio de Windows ([[start_blocker]]).
4. `IiBar bar` ([[ii_bar]]). Si arranca, se crea todo lo demás con `bar.CurrentColors()`:
   - Ventanas: [[sidebar_left]], [[sidebar_right]], [[osd]], [[color_picker]],
     [[edge_sliders]], [[launcher]], [[start_menu]], [[hotkeys]], [[widgets]], [[dock]], [[snow]]
     y [[settings_window]].
5. `apply_look()`: aplica a todas las ventanas el tamaño y la ampliación del dock, la Navidad, el
   ancho de los paneles y la nieve.
6. `DCompWindow::RunMessageLoop()`.
7. Al salir:
   - Se ponen a `nullptr` los callbacks.
   - Se restaura la barra de tareas.
   - Si se pidió reinicio (`on_restart`), se lanza otro `loom-shell.exe --open-settings`.

## Callbacks principales
| Origen | Callback | Efecto |
| --- | --- | --- |
| barra | `on_left_sidebar`, `on_right_sidebar` | abrir paneles |
| barra | `on_theme` | `SetColors` en todas las ventanas ([[Tema y colores]]) |
| barra | `on_audio`, `on_brightness_step`, `on_volume_wheel` | [[osd]], [[sidebar_right]], [[edge_sliders]] |
| barra | `on_fullscreen` | apartar el dock, los atajos, los bordes y la nieve |
| barra | `on_foreground` | dock e Inicio ante el Inicio o la búsqueda de Windows |
| barra | `on_media`, `on_resources` | [[widgets]] |
| dock | `on_apps` | abrir [[start_menu]] (o el [[launcher]]) |
| dock | `on_pinned` | guardar `dock_pinned` |
| ajustes | `on_change` | guardar y aplicar en vivo |
| ajustes | `on_restart` | reiniciar el shell |
| buscador | `on_snow`, `on_settings` | nieve y ajustes |

[[hotkeys]] registra Alt+Espacio, Win+Alt+A/N/I, Ctrl+Win+Shift+D y los disparadores del Inicio.
