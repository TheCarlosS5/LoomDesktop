---
tipo: modulo
capa: host
fuente: [apps/host/src/main.cpp]
aliases: [supervisor]
tags: [loom/host]
---

# loom-host.exe

Supervisor pequeño (~2 MB):
- **Job Object:** lanza `loom-shell.exe` dentro de uno con `KILL_ON_JOB_CLOSE`.
- **Reinicios:** lo reinicia si se cae, con un límite de reintentos.
- **Pánico:** registra `Ctrl+Alt+Shift+R` para matarlo.
- **Barra de tareas:** puede restaurarla ([[taskbar]]).

Ver [[Modelo de procesos]].
