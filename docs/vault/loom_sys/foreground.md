---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/foreground.h, libs/sys/src/foreground.cpp]
aliases: [ForegroundWatcher, ventana activa]
tags: [loom/sys]
---

# foreground

`ForegroundWatcher`: sigue la ventana activa con WinEvents, sin sondeo.
- **Detecta:** cambios de foco, restauraciones y cambios de título.
- **Inicio y búsqueda de Windows:** sabe cuándo tienen el foco. Así el [[dock]] y el [[start_menu]]
  se apartan.
- **Consumidor:** la [[ii_bar]] muestra el título y lo reparte con `on_foreground`.
