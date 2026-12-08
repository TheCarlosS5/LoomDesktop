---
tipo: modulo
capa: shell
fuente: [apps/shell/src/edge_sliders.h, apps/shell/src/edge_sliders.cpp]
aliases: [Deslizadores de borde, EdgeSliders, EdgeStrip]
tags: [loom/shell]
---

# edge_sliders

Idea de Caelestia: al tocar la mitad de un borde lateral entra un deslizador alto (210 DIP).
- **Borde derecho:** volumen. Un clic en el icono lo silencia.
- **Borde izquierdo:** brillo. No aparece si la pantalla no lo permite.
- **Control:** se arrastra o se usa la rueda. Se va al apartar el ratón.
- **`EdgeStrip`:** franja invisible de 1 px que avisa del contacto. [[dock]] usa otra igual en el
  borde inferior.
- **Datos:**
  - Brillo: a través de [[sidebar_right]].
  - Audio: [[audio]].
- **Pantalla completa:** se desactiva (`on_fullscreen` en [[shell-main]]).
- **Ajuste:** `edge_sliders`.
