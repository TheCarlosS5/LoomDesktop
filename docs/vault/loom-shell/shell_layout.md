---
tipo: modulo
capa: shell
fuente: [apps/shell/src/shell_layout.h]
aliases: [Banda del dock, SidePanelArea]
tags: [loom/shell]
---

# shell_layout

Datos de disposición que comparten el [[dock]] y los paneles.
- **`g_flipped`** (v1.8.0, Windows Glass): la barra ([[ii_bar]]) abajo y el dock arriba.
  - Se lee de `layout` al arrancar y cambia en vivo con `ApplyLayout()` en la barra, el dock y
    [[corner_pill]].
  - Lo consultan [[start_menu]] (cuelga bajo el dock), [[top_hub]] (sobre la barra), los popups de
    [[tray_popup]], las vistas previas y menús del dock, y [[snow]] (suelo).
  - Con el dock arriba no hay zoom.
- **`g_dock_reserve`:** la banda AppBar que reserva el dock fijo.
- **`g_dock_bar`:** la píldora visible del dock, sin sombra.
- **`SidePanelArea(left, right)`:** el área de trabajo, alargada hasta abajo si la tarjeta del panel
  no pisa la píldora.

  La usan [[sidebar_left]] y [[sidebar_right]]. Solo cuenta la parte visible: con sombras y márgenes,
  un dock ancho bloqueaba sin motivo.
