---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/start_blocker.h, libs/sys/src/start_blocker.cpp]
aliases: [StartBlocker]
tags: [loom/sys]
---

# start_blocker

Mantiene cerrado el Inicio de Windows mientras Loom corre.
- **Cómo:** un gancho de teclado de bajo nivel en su propio hilo. Una pulsación sola de Win pasa a
  ser Win+0x97, y Ctrl+Esc pasa a ser Ctrl+0x97. Windows ve una combinación y no abre su Inicio.
- **Resultado:** Loom recibe esos atajos ([[hotkeys]]), que traen permiso para tomar el primer plano,
  y abre [[start_menu]].
- **Win+tecla:** todas las demás combinaciones (Win+E, Win+D…) pasan intactas.
- **Se puede desactivar** en los ajustes ([[settings]]).
