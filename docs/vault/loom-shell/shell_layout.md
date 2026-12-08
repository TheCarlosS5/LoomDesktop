---
tipo: modulo
capa: shell
fuente: [apps/shell/src/shell_layout.h]
aliases: [Banda del dock, SidePanelArea]
tags: [loom/shell]
---

# shell_layout

Datos de disposición que comparten el [[dock]] y los paneles.
- **`g_dock_reserve`:** la banda AppBar que reserva el dock fijo.
- **`g_dock_bar`:** la píldora visible del dock, sin sombra.
- **`SidePanelArea(left, right)`:** el área de trabajo, alargada hasta abajo si la tarjeta del panel
  no pisa la píldora.

  La usan [[sidebar_left]] y [[sidebar_right]]. Solo cuenta la parte visible: con sombras y márgenes,
  un dock ancho bloqueaba sin motivo.
