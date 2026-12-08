---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/render/painter.h, libs/m3e/src/render/painter.cpp]
aliases: [Painter]
tags: [loom/m3e]
---

# painter

`Painter`: ayudante de dibujo por fotograma sobre `ID2D1DeviceContext5`, en DIP.
- **Formas:**
  - rectángulos redondeados (`kFull` = píldora)
  - círculos, arcos, porciones
  - la pieza cóncava de las esquinas de pantalla
- **Contenido:**
  - Texto de una línea con elipsis y layouts preparados.
  - Iconos Material Symbols por nombre ([[type_engine]]).
  - Trazados SVG en caché ([[svg_path]]).
  - Bitmaps con filtrado de alta calidad.
