---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/taskbar.h, libs/sys/src/taskbar.cpp]
aliases: [TaskbarHider, barra de tareas]
tags: [loom/sys]
---

# taskbar

`TaskbarHider`: oculta las barras de tareas de Explorer mientras Loom corre.
- **Cómo:** auto-ocultar (libera el área de trabajo) y `SW_HIDE`.
- **Si Explorer la vuelve a mostrar:** un WinEvent `EVENT_OBJECT_SHOW` la oculta otra vez. Esos
  vaivenes mueven la bandeja de Explorer delante de la de Loom ([[tray_host]]).
- **Restaurar:** el estado original se guarda en `taskbar-restore`. Lo restauran:
  - una salida normal
  - el cierre por fallo ([[crash]])
  - [[loom-host]]
  - el siguiente arranque
  - `--restore-taskbar`
