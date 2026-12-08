---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/crash.h, libs/core/src/crash.cpp]
aliases: [InstallCrashHandler]
tags: [loom/core]
---

# crash

Filtro de excepciones no controladas.
- **Volcado:** escribe un minidump en `crashes\`.
- **Limpieza:** antes del volcado ejecuta `SetCrashCleanup`; [[shell-main]] lo usa para restaurar la
  barra de tareas ([[taskbar]]).
