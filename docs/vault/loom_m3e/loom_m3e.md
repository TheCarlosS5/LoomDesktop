---
tipo: indice
capa: m3e
tags: [loom/m3e]
---

# loom_m3e: motor gráfico

Biblioteca en `libs/m3e/`; los encabezados están en `include/loom/m3e/`. No sabe nada de ii ni de
Loom: solo dibuja y anima. Ver [[Motor de ventanas]].

- **render:**
  - [[dcomp_window]]: la clase base de todas las ventanas.
  - [[gpu]]: dispositivos compartidos.
  - [[painter]]: primitivas de dibujo.
  - [[svg_path]]: trazados SVG.
- **motion:** [[spring]].
- **tokens:** [[palette]] y [[ii_theme]] (incluye `shapes.h`).
- **text:** [[type_engine]], [[rich_text]] y [[text_field]].
- **widgets:** [[primitives]].
- **layout:** [[yoga_node]].

Depende de [[loom_core]] y de MCU/Yoga ([[Dependencias externas]]).
