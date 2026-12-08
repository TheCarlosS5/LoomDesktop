---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/log.h, libs/core/src/log.cpp]
aliases: [LogInfo]
tags: [loom/core]
---

# log

Registro en `%LOCALAPPDATA%\LoomDesktop\logs\<app>.log` y en `OutputDebugStringW`. Es seguro entre
hilos.
- **Funciones:** `LogDebug`, `LogInfo`, `LogWarn` y `LogError`.
- **Primer sitio a mirar** cuando algo falla. Por ejemplo, [[tray_host]] registra cada icono nuevo.
