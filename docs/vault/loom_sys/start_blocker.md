---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/start_blocker.h, libs/sys/src/start_blocker.cpp]
aliases: [StartBlocker]
tags: [loom/sys]
---

# start_blocker

Mantiene cerrado el Inicio de Windows mientras Loom corre.
- **Cómo:** un gancho de teclado de bajo nivel en su propio hilo retiene la pulsación sola de `Win`
  (no envía `Win DOWN` a Windows mientras no se pulse otra tecla). Al soltar `Win` solo, lo descarta
  por completo y dispara la tecla virtual libre `0x97` sin modificadores (`kHotkeyStartWin`, con
  permiso de primer plano). Así Windows nunca llega a ver un `Win` suelto ni en dobles o múltiples
  pulsaciones rápidas. Si se pulsa otra tecla mientras `Win` está presionada (`Win+E`, `Win+R`,
  `Win+Shift+S`, `Win+Alt+I`…), inyecta `Win DOWN` + esa tecla atómicamente en orden exacto.
- **Resultado:** Loom recibe `0x97` / `Ctrl+0x97` ([[hotkeys]], sin `MOD_NOREPEAT` en los de Inicio)
  y alterna [[start_menu]]. Si el Inicio de Windows llega a asomar desde una ventana admin tras cerrar
  el de Loom (`RecentlyDismissed`), `DismissWindowsStart()` lo cierra en lugar de reabrir el de Loom.
- **Win+tecla:** todas las demás combinaciones (Win+E, Win+D…) pasan intactas.
- **Se puede desactivar** en los ajustes ([[settings]]).
