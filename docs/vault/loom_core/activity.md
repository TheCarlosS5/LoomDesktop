---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/activity.h]
aliases: [NoteLaunch]
tags: [loom/core]
---

# activity

`NoteLaunch()` / `LaunchedRecently()` registran cuándo Loom abrió una app o una URI.
- **Para qué:** un panel que se cierra justo después no le devuelve el foco a la ventana anterior,
  porque la app nueva quedaría detrás ([[dcomp_window]]).
