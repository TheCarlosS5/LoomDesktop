---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/window_utils.h, libs/sys/src/window_utils.cpp]
aliases: [IsTaskbarWindow, AppIdentity]
tags: [loom/sys]
---

# window_utils

Utilidades de ventanas:
- Si una ventana sale en la barra de tareas: visible, sin dueño, con título, no es de Loom.
- Título sin `WM_GETTEXT` (para no colgarse).
- El proceso real de una app UWP.
- La descripción del ejecutable.
- La identidad para agrupar (AUMID).
- Encontrar la `Shell_TrayWnd` de Explorer.

Lo usan [[window_tracker]], [[taskbar]] y [[tray_host]].
