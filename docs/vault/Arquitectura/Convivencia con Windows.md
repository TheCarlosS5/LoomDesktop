---
tipo: concepto
tags: [loom/arquitectura, loom/sys]
---

# Convivencia con Windows

Loom se pone encima de Explorer y le quita sitio sin romper nada.

| Pieza | Cómo | Nota |
| --- | --- | --- |
| Barra superior | AppBar (`SHAppBarMessage`) reserva el borde superior | [[appbar]], [[ii_bar]] |
| Barra de tareas | auto-ocultar y `SW_HIDE` de la principal, vigilado (se reaplica si alguien lo quita); se restaura al salir, en el cierre por fallo, con loom-host o al siguiente arranque | [[taskbar]] |
| Inicio | Un gancho de teclado convierte Win o Ctrl+Esc en un atajo de Loom | [[start_blocker]], [[start_menu]] |
| Bandeja | Ventana propia `Shell_TrayWnd` delante de la de Explorer; reenvía todo a Explorer | [[tray_host]] |
| Dock fijo | AppBar inferior | [[dock]] |
| Pantalla completa | `ABN_FULLSCREENAPP` (más una revisión al arrancar): se apartan la barra, el dock, los atajos, la nieve y los bordes | [[ii_bar]], [[hotkeys]] |
| Atajos | `RegisterHotKey` con Win+Alt (Windows se queda sus Win+letra) | [[hotkeys]] |
| Ventana activa | WinEvents, sin sondeo | [[foreground]] |
| Apps abiertas | `RegisterShellHookWindow` | [[window_tracker]] |
| Escritorios virtuales | Registro de Explorer + `IVirtualDesktopManager` | [[vdesk]] |
| Sonido de notificaciones | Valor del registro; se guarda el original | [[tones]] |

**Si Loom se cae:**
- Explorer suelta las reservas AppBar.
- El cierre por fallo ([[crash]]) restaura la barra de tareas.
- La bandeja de Explorer ya tenía todos los iconos, porque Loom se los reenvía.
