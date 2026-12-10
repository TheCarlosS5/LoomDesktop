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
- **Filtro de apps (`IsAppWindow`):** descarta ventanas `WS_CHILD` y las que no son su propia raíz
  (`GA_ROOT`). Así las pestañas y emergentes de Chromium no cuentan como apps (issue #27).
- **Activar y minimizar a través de UIPI:**
  - `ActivateWindow` cae a `SwitchToThisWindow` si `ShowWindowAsync`/`SetForegroundWindow` fallan;
  - `MinimizeWindow` cae a `WM_SYSCOMMAND/SC_MINIMIZE`.

  Las ventanas elevadas, como el Administrador de tareas, rechazan las primeras (issues #23, #25).
- **`SaveFxGuard` / `RestoreFxGuard`:** apunta en `fx-guard.txt` las ventanas que [[window_fx]] oculta
  con alfa 0, y el valor original de la animación de minimizar. Si Loom muere, el siguiente arranque
  (o [[loom-host]]) las devuelve.

Lo usan [[window_tracker]], [[taskbar]] y [[tray_host]].
