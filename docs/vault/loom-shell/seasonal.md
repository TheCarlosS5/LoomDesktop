---
tipo: modulo
capa: shell
fuente: [apps/shell/src/seasonal.h, apps/shell/src/seasonal.cpp]
aliases: [Navidad, Tema de temporada]
tags: [loom/shell]
---

# seasonal

Decoraciones de temporada que se dibujan sobre los iconos de Loom.
- **`DrawSantaHat`:** cono de béziers, borde de piel y pompón, inclinado. Aparece en:
  - el inicio del [[dock]]
  - el botón izquierdo de la [[ii_bar]]
  - el avatar del [[start_menu]]
  - el widget de perfil ([[widgets]])
- **`DrawFairyLights`:** cable caído con bombillas de colores, sobre el [[dock]].
- **Cuándo se activa:** `LoomSettings::Christmas()` ([[settings]]). En modo `auto` va del 1 de
  diciembre al 6 de enero.
