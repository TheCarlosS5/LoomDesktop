---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/window_tracker.h, libs/sys/src/window_tracker.cpp]
aliases: [WindowTracker, IconPixels]
tags: [loom/sys]
---

# window_tracker

`WindowTracker`: las apps abiertas y fijadas para el [[dock]].
- **Eventos:** `RegisterShellHookWindow`.
- **Agrupación:** por AppUserModelID ([[window_utils]]).
- **Iconos:**
  - Se decodifican en el hilo de servicio (`IconPixels`, con una copia desaturada para el modo
    monocromo).
  - `DecodeIcon` pide la versión de 256 px a `IShellItemImageFactory` y la reduce con WIC.
  - **Iconos antiguos:** sin una versión grande real, Windows dibuja el pequeño enmarcado; si la de
    48 px difiere mucho (`AlphaDistance > 0,2`), se usa esa. Se comprueba siempre
    ([[Trampas conocidas]] n.º 4).
