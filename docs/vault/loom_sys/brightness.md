---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/brightness.h, libs/sys/src/brightness.cpp]
aliases: [BrightnessService, brillo]
tags: [loom/sys]
---

# brightness

`BrightnessService`: brillo de la pantalla principal.
- **Fuentes:** WMI en paneles integrados y DDC/CI en monitores externos.
- **Hilo propio:** esas llamadas pueden colgarse. Solo se aplica el último valor pedido.
- **Un solo servicio en el shell:** lo tiene [[sidebar_right]]; [[edge_sliders]] y la [[ii_bar]]
  pasan por él.
- **Lectura:** algunos monitores dicen 0 aunque no lo estén.
