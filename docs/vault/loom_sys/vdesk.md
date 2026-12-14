---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/vdesk.h, libs/sys/src/vdesk.cpp]
aliases: [VirtualDesktopService, escritorios virtuales]
tags: [loom/sys]
---

# vdesk

Escritorios virtuales solo por medios documentados:
- **Estado:** los valores de registro de Explorer, vigilados con `RegNotifyChangeKeyValue`.
- **Colocación de ventanas:** `IVirtualDesktopManager`.
- **Cambiar de escritorio:** con los atajos Ctrl+Win+Flechas de Windows.
- **Se muestran en:** la [[ii_bar]].

La limpieza registrada en AtStop libera la interfaz COM, el evento y la clave antes de finalizar el hilo.
