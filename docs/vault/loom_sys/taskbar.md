---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/taskbar.h, libs/sys/src/taskbar.cpp]
aliases: [TaskbarHider, barra de tareas]
tags: [loom/sys]
---

# taskbar

`TaskbarHider`: oculta la barra de tareas principal de Explorer mientras Loom corre (las de otros
monitores quedan con ocultar automático: la barra y el dock de Loom viven en el principal).
- **Cómo:** auto-ocultar (libera el área de trabajo) y `SW_HIDE`.
- **Si Explorer la vuelve a mostrar:** un WinEvent `EVENT_OBJECT_SHOW` la oculta otra vez. Esos
  vaivenes mueven la bandeja de Explorer delante de la de Loom ([[tray_host]]).
- **Restaurar:** el estado original se guarda en `taskbar-restore`. Lo restauran:
  - una salida normal
  - el cierre por fallo ([[crash]])
  - [[loom-host]]
  - el siguiente arranque
  - `--restore-taskbar`
- **Vigilancia (v1.7.1):** una ventana auxiliar escucha `WM_SETTINGCHANGE` (`SPI_SETWORKAREA`) y un
  temporizador de 2 s durante 2 min. Si alguien quitó el auto-ocultar, `Check()` lo vuelve a poner y
  escribe `0` en `taskbar-restore` (al salir quedará fijada). Sin esto, el área de trabajo reserva la
  franja de la barra y el dock flota encima de un hueco vacío ([[Trampas conocidas]]).
- **Explorer aún no existe:** `Hide()` devuelve `true` igualmente y `TryStart()` lo reintenta con
  `TaskbarCreated` o el temporizador; el estado original se guarda solo cuando se puede leer.
- **En vivo:** [[settings_window]] → Sistema llama `Hide()` / `Restore()` sin reiniciar ([[shell-main]]).
