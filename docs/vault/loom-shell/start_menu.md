---
tipo: modulo
capa: shell
fuente: [apps/shell/src/start_menu.h, apps/shell/src/start_menu.cpp, apps/shell/src/start_content.cpp]
aliases: [Inicio, Inicio de Loom, StartMenu]
tags: [loom/shell]
---

# start_menu: Inicio de Loom

Sustituye al Inicio de Windows mientras Loom corre. La tecla Win y Ctrl+Esc llegan por
[[start_blocker]] → [[hotkeys]].

**Contenido:**
- Búsqueda integrada con TextField (incluye pegado directo con `Ctrl+V`). Los prefijos avanzados y la última fila abren [[launcher]].
- Archivos ofrece carpetas y hasta doce recientes locales del catálogo. Sistema reúne 22 destinos de ajustes y herramientas del sistema.
- Tab y Mayús+Tab recorren las secciones. Las filas mantienen su identidad al refrescar el catálogo.
- Cuadrícula de apps ancladas (`start-pins.tsv`).
- «Todas las aplicaciones» por letra ([[app_catalog]]).
- Abajo: usuario (avatar con gorrito en Navidad, [[seasonal]]), ajustes, archivos y apagado
  ([[power]]).

**Dónde se abre:** centrado sobre el [[dock]]. Mientras está abierto, el dock se queda visible.
